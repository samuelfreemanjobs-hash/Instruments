#include "SynthEngine.h"

namespace junovax::dsp
{
namespace
{
float midiNoteToHz (int note) noexcept
{
    return 440.0f * std::pow (2.0f, (static_cast<float> (note) - 69.0f) / 12.0f);
}

float normToCutoffHz (float norm, double sampleRate) noexcept
{
    const float minHz = 40.0f;
    const float maxHz = static_cast<float> (sampleRate * 0.45);
    return minHz * std::pow (maxHz / minHz, juce::jlimit (0.0f, 1.0f, norm));
}

float hpfHzForMode (int mode, double sampleRate) noexcept
{
    juce::ignoreUnused (sampleRate);
    switch (juce::jlimit (0, 3, mode))
    {
        case 1:
            return 80.0f;
        case 2:
            return 120.0f;
        case 3:
            return 220.0f;
        case 0:
        default:
            return 20.0f;
    }
}
} // namespace

void SynthEngine::prepare (double sampleRate, int maxBlockSize) noexcept
{
    juce::ignoreUnused (maxBlockSize);
    sampleRate_ = sampleRate;
    spec_.sampleRate = sampleRate;
    spec_.maximumBlockSize = static_cast<juce::uint32> (maxBlockSize);
    spec_.numChannels = 1;

    diagTone_.prepare (sampleRate);
    masterGain_.reset (sampleRate, 0.02);
    masterGain_.setCurrentAndTargetValue (1.0f);
    initParamSmoothers();

    mipOsc_.prepare (sampleRate);

    for (auto& v : voices_)
    {
        v.ladder1x.prepare (sampleRate);
        v.ladder2x.prepare (sampleRate * 2.0);
        v.ladder4x.prepare (sampleRate * 4.0);
        v.ampEnv.setSampleRate (sampleRate);
        v.filtEnv.setSampleRate (sampleRate);
        v.analogDrift.seed (rng_);
    }

    hpfL_.prepare (spec_);
    hpfR_.prepare (spec_);
    {
        constexpr float kHpfMixSlewMs = 72.0f;
        constexpr float kHpfCoefSlewMs = 52.0f;
        const float sr = static_cast<float> (sampleRate);
        hpfMixSlew_ = 1.0f - std::exp (-1.0f / (kHpfMixSlewMs * 0.001f * sr));
        hpfCoefSlew_ = 1.0f - std::exp (-1.0f / (kHpfCoefSlewMs * 0.001f * sr));
        hpfMix_ = 0.0f;
        hpfMixTarget_ = 0.0f;
        hpfActiveMode_ = 0;
        hpfCoefHz_ = 220.0f;
        hpfCoefHzTarget_ = 220.0f;
        hpfLastCoefHz_ = -1.0f;
        applyHpfCoefficients (220.0f);
    }
    chorus_.prepare (sampleRate);
    rng_.setSeed (0x4a434u);
    reset();
}

void SynthEngine::applyVcfSmoothTime() noexcept
{
    const double vcfSmoothSec = params_.measurementLegacySlowVcfSmooth ? 0.028 : 0.008;
    smFilterCutoff_.reset (sampleRate_, vcfSmoothSec);
    smFilterRes_.reset (sampleRate_, vcfSmoothSec);
}

void SynthEngine::initParamSmoothers() noexcept
{
    constexpr double vcfSmoothSec = 0.008;
    constexpr double smoothSec = 0.01;
    smFilterCutoff_.reset (sampleRate_, vcfSmoothSec);
    smFilterRes_.reset (sampleRate_, vcfSmoothSec);
    smPwm_.reset (sampleRate_, smoothSec);
    smSubLvl_.reset (sampleRate_, smoothSec);
    smNoise_.reset (sampleRate_, smoothSec);
    smVcfDrive_.reset (sampleRate_, smoothSec);
    smFilterCutoff_.setCurrentAndTargetValue (params_.filterCutoff);
    smFilterRes_.setCurrentAndTargetValue (params_.filterRes);
    smPwm_.setCurrentAndTargetValue (params_.dcoPwm);
    smSubLvl_.setCurrentAndTargetValue (params_.dcoSubLvl);
    smNoise_.setCurrentAndTargetValue (params_.dcoNoise);
    smVcfDrive_.setCurrentAndTargetValue (params_.vcfDrive);
}

void SynthEngine::reset() noexcept
{
    diagTone_.reset();
    for (auto& v : voices_)
    {
        v.note = -1;
        v.keyDown = false;
        v.ampEnv.reset();
        v.filtEnv.reset();
        v.phase = 0.0;
        v.subPhase = 0.0;
        v.lastOscSample = 0.0f;
        v.ladder1x.reset();
        v.ladder2x.reset();
        v.ladder4x.reset();
        v.analogDrift.seed (rng_);
    }
    lfoPhase_ = 0.0f;
    lfoDelaySamples_ = params_.lfoDelay * static_cast<float> (sampleRate_);
    chorus_.reset();
    hpfMix_ = 0.0f;
    hpfMixTarget_ = 0.0f;
    hpfActiveMode_ = 0;
    hpfCoefHz_ = 220.0f;
    hpfCoefHzTarget_ = 220.0f;
    hpfL_.reset();
    hpfR_.reset();
}

void SynthEngine::panic() noexcept
{
    reset();
    diagTone_.setEnabled (false);
}

void SynthEngine::applyHpfCoefficients (float hz) noexcept
{
    hz = juce::jlimit (20.0f, static_cast<float> (sampleRate_ * 0.45f), hz);
    if (std::abs (hz - hpfLastCoefHz_) < 0.5f)
        return;
    hpfLastCoefHz_ = hz;
    auto hpfCoefs = juce::dsp::IIR::Coefficients<float>::makeHighPass (sampleRate_, hz);
    *hpfL_.coefficients = *hpfCoefs;
    *hpfR_.coefficients = *hpfCoefs;
}

void SynthEngine::setParams (const RuntimeParams& p) noexcept
{
    const bool vcfSmoothChanged = p.measurementLegacyFastVcfSmooth != params_.measurementLegacyFastVcfSmooth
                                    || p.measurementLegacyVcfCoeffSnap != params_.measurementLegacyVcfCoeffSnap;
    const bool slowVcfSmoothChanged = p.measurementLegacySlowVcfSmooth != params_.measurementLegacySlowVcfSmooth;
    const int prevHpfMode = params_.hpfMode;
    params_ = p;
    updateEnvelopes();
    if (vcfSmoothChanged || slowVcfSmoothChanged)
        applyVcfSmoothTime();
    if (p.measurementLegacyVcfParamSnap)
    {
        smFilterCutoff_.setCurrentAndTargetValue (p.filterCutoff);
        smFilterRes_.setCurrentAndTargetValue (p.filterRes);
    }
    else
    {
        smFilterCutoff_.setTargetValue (p.filterCutoff);
        smFilterRes_.setTargetValue (p.filterRes);
    }
    smPwm_.setTargetValue (p.dcoPwm);
    smSubLvl_.setTargetValue (p.dcoSubLvl);
    smNoise_.setTargetValue (p.dcoNoise);
    smVcfDrive_.setTargetValue (p.vcfDrive);
    hpfMixTarget_ = params_.hpfMode > 0 ? 1.0f : 0.0f;
    chorus_.setMeasurementLegacy (params_.measurementLegacyChorus);
    if (params_.hpfMode > 0)
    {
        hpfActiveMode_ = params_.hpfMode;
        hpfCoefHzTarget_ = hpfHzForMode (params_.hpfMode, sampleRate_);
    }
    else if (params_.measurementLegacyHpfBypassSnap)
    {
        hpfActiveMode_ = 0;
        hpfCoefHzTarget_ = hpfCoefHz_;
    }
    else if (hpfMix_ < 1.0e-5f && hpfMixTarget_ < 1.0e-5f)
    {
        hpfActiveMode_ = 0;
        hpfCoefHzTarget_ = hpfCoefHz_;
    }
    if (params_.measurementLegacyHpfCoeffSnap)
    {
        if (params_.hpfMode > prevHpfMode && params_.hpfMode > 0)
        {
            hpfL_.reset();
            hpfR_.reset();
        }
        hpfMix_ = hpfMixTarget_;
        if (params_.hpfMode > 0)
        {
            hpfCoefHz_ = hpfCoefHzTarget_;
            applyHpfCoefficients (hpfCoefHz_);
        }
    }
    juce::ignoreUnused (prevHpfMode);
}

void SynthEngine::updateEnvelopes() noexcept
{
    for (auto& v : voices_)
    {
        v.ampEnv.setParameters (params_.ampAttack, params_.ampDecay, params_.ampSustain, params_.ampRelease);
        v.filtEnv.setParameters (params_.filtAttack, params_.filtDecay, params_.filtSustain, params_.filtRelease);
    }
}

int SynthEngine::maxPolyVoices() const noexcept
{
    if (params_.voiceMode == 4)
        return 6;
    return kMaxVoices;
}

int SynthEngine::filterOversampleFactor() const noexcept
{
    if (params_.measurementOsFactor > 0)
        return juce::jlimit (1, 4, params_.measurementOsFactor);
    if (params_.oversampleMode >= 2)
        return 4;
    if (params_.oversampleMode >= 1)
        return 2;
    return 1;
}

float SynthEngine::readAndResetPeak() noexcept
{
    const float p = peakHold_;
    peakHold_ = 0.0f;
    return p;
}

std::uint8_t SynthEngine::getActiveVoiceMask() const noexcept
{
    std::uint8_t mask = 0;
    const int limit = maxPolyVoices();
    for (int i = 0; i < limit; ++i)
    {
        const auto& v = voices_[static_cast<std::size_t> (i)];
        if (v.ampEnv.isActive() || v.keyDown)
            mask = static_cast<std::uint8_t> (mask | (1u << i));
    }
    return mask;
}

float SynthEngine::polyBlep (float phase, float inc) const noexcept
{
    if (inc <= 0.0f)
        return 0.0f;
    if (phase < inc)
    {
        const float t = phase / inc;
        return t + t - t * t - 1.0f;
    }
    if (phase + inc > 1.0f)
    {
        const float t = (phase - 1.0f) / inc;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

float SynthEngine::blepPulse (float phase, float inc, float pw) const noexcept
{
    pw = juce::jlimit (0.05f, 0.95f, pw);
    float out = phase < pw ? 1.0f : -1.0f;
    out -= polyBlep (phase, inc);
    const float phase2 = std::fmod (phase - pw + 1.0f, 1.0f);
    out += polyBlep (phase2, inc);
    return out;
}

float SynthEngine::lfoValueAtPhase (float phase) const noexcept
{
    switch (params_.lfoWaveform)
    {
        case 1:
            return phase < 0.5f ? 1.0f : -1.0f;
        case 2:
            return lfoRandHold_;
        case 0:
        default:
            return std::sin (phase * juce::MathConstants<float>::twoPi);
    }
}

int SynthEngine::findFreeVoice() noexcept
{
    const int limit = maxPolyVoices();
    for (int i = 0; i < limit; ++i)
    {
        const auto& v = voices_[static_cast<std::size_t> (i)];
        if (v.note < 0 && ! v.ampEnv.isActive())
            return i;
    }
    for (int i = 0; i < limit; ++i)
    {
        const auto& v = voices_[static_cast<std::size_t> (i)];
        if (! v.keyDown && ! v.ampEnv.isActive())
            return i;
    }
    if (params_.measurementLegacyVoiceSteal)
        return 0;

    if (params_.measurementPr159VoiceStealRegression)
    {
        int stealIdx = 0;
        float stealScore = 1.0e9f;
        for (int i = 0; i < limit; ++i)
        {
            const auto& v = voices_[static_cast<std::size_t> (i)];
            float score = v.ampEnv.getCurrentLevel();
            if (! v.keyDown)
                score *= 0.35f;
            const auto& cur = voices_[static_cast<std::size_t> (stealIdx)];
            if (score < stealScore
                || (std::abs (score - stealScore) < 1.0e-4f && v.voiceAge > cur.voiceAge))
            {
                stealScore = score;
                stealIdx = i;
            }
        }
        return stealIdx;
    }

    auto considerSteal = [&] (bool releaseTailOnly)
    {
        int best = -1;
        float bestScore = 1.0e9f;
        for (int i = 0; i < limit; ++i)
        {
            const auto& v = voices_[static_cast<std::size_t> (i)];
            if (v.note < 0)
                continue;
            if (releaseTailOnly && v.keyDown)
                continue;
            float score = v.ampEnv.getCurrentLevel();
            if (! v.keyDown)
                score *= 0.12f;
            if (best < 0)
            {
                best = i;
                bestScore = score;
                continue;
            }
            const auto& cur = voices_[static_cast<std::size_t> (best)];
            if (score < bestScore
                || (std::abs (score - bestScore) < 1.0e-4f && v.voiceAge < cur.voiceAge))
            {
                bestScore = score;
                best = i;
            }
        }
        return best;
    };

    if (const int releaseVictim = considerSteal (true); releaseVictim >= 0)
        return releaseVictim;
    if (const int anyVictim = considerSteal (false); anyVictim >= 0)
        return anyVictim;
    return 0;
}

int SynthEngine::findVoiceForNote (int note) noexcept
{
    const int limit = maxPolyVoices();
    for (int i = 0; i < limit; ++i)
        if (voices_[static_cast<std::size_t> (i)].note == note)
            return i;
    return -1;
}

void SynthEngine::startVoice (Voice& v, int note, float velocity, bool retrigger) noexcept
{
    juce::ignoreUnused (velocity);
    const float target = midiNoteToHz (note);
    if (params_.voiceMode == 3 && ! retrigger)
    {
        monoGlideFreq_ = v.frequency;
        v.frequency = monoGlideFreq_;
    }
    else
    {
        v.frequency = target;
    }
    const int prevNote = v.note;
    const bool wasKeyDown = v.keyDown;
    const bool sameNoteRetrig = retrigger && note == prevNote;

    v.note = note;
    v.keyDown = true;
    v.voiceAge = ++nextVoiceAge_;
    if (! sameNoteRetrig)
        v.analogDrift.seed (rng_);

    const bool resetFilterState = ! sameNoteRetrig || params_.measurementLegacyRetriggerFilterReset;
    if (resetFilterState)
    {
        v.ladder1x.reset();
        v.ladder2x.reset();
        v.ladder4x.reset();
    }

    if (! sameNoteRetrig)
    {
        v.phase = 0.0;
        v.subPhase = 0.0;
        v.lastOscSample = 0.0f;
    }

    if (sameNoteRetrig && ! params_.measurementLegacyAmpRetrigger)
    {
        if (params_.measurementLegacyLegatoSkipStages)
        {
            v.ampEnv.noteOnLegatoLegacySkip();
            v.filtEnv.noteOnLegatoLegacySkip();
        }
        else
        {
            const bool softenLegato = ! params_.measurementLegacyLegatoAmpPunch;
            v.ampEnv.noteOnLegato (softenLegato);
            if (params_.measurementLegacyFiltLegatoRetrig)
                v.filtEnv.noteOnLegato (softenLegato);
            else if (! wasKeyDown && ! params_.measurementLegacyPolyReleaseFiltBug)
                v.filtEnv.noteOn();
            if (softenLegato)
            {
                constexpr float kLegatoLadderDamp = 0.88f;
                v.ladder1x.dampState (kLegatoLadderDamp);
                v.ladder2x.dampState (kLegatoLadderDamp);
                v.ladder4x.dampState (kLegatoLadderDamp);
            }
        }
    }
    else
    {
        v.ampEnv.noteOn();
        v.filtEnv.noteOn();
    }
    monoActiveNote_ = note;
}

void SynthEngine::releaseVoice (Voice& v) noexcept
{
    v.keyDown = false;
    v.ampEnv.noteOff();
    v.filtEnv.noteOff();
}

void SynthEngine::handleMidi (const juce::MidiBuffer& midi) noexcept
{
    const bool unison = params_.voiceMode == 2;
    const bool mono = params_.voiceMode == 3;

    for (const auto metadata : midi)
    {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn())
        {
            const int note = msg.getNoteNumber();
            const float vel = msg.getFloatVelocity();
            if (mono)
            {
                for (auto& v : voices_)
                    if (v.note >= 0)
                        releaseVoice (v);
                startVoice (voices_[0], note, vel, voices_[0].note < 0);
            }
            else if (unison)
            {
                for (int i = 0; i < kMaxVoices; ++i)
                {
                    auto& v = voices_[static_cast<std::size_t> (i)];
                    v.detuneCents = (static_cast<float> (i) - (kMaxVoices - 1) * 0.5f) * (params_.detune * 0.15f);
                    startVoice (v, note, vel, true);
                }
            }
            else
            {
                const int idx = findVoiceForNote (note);
                if (idx >= 0)
                    startVoice (voices_[static_cast<std::size_t> (idx)], note, vel, true);
                else
                    startVoice (voices_[static_cast<std::size_t> (findFreeVoice())], note, vel, true);
            }
        }
        else if (msg.isNoteOff())
        {
            const int note = msg.getNoteNumber();
            if (mono)
            {
                if (voices_[0].note == note)
                    releaseVoice (voices_[0]);
            }
            else if (unison)
            {
                for (auto& v : voices_)
                    if (v.note == note)
                        releaseVoice (v);
            }
            else if (const int idx = findVoiceForNote (note); idx >= 0)
            {
                releaseVoice (voices_[static_cast<std::size_t> (idx)]);
            }
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            panic();
        }
    }
}

float SynthEngine::cutoffHzForVoice (const Voice& v, float filtEnvLevel, float lfo, float smCutoff) const noexcept
{
    const float base = normToCutoffHz (smCutoff, sampleRate_) * v.analogDrift.cutoffMul (params_.drift);
    const float envAmt = params_.vcfEnv * 0.01f;
    const float lfoAmt = params_.vcfLfo * 0.01f;
    const float keyTrack = params_.vcfKey * 0.01f;
    const float noteOffset = static_cast<float> (v.note - 60) / 12.0f;
  #if ! JUCE_MINGW
    const float env = params_.vcfEnvInv ? (1.0f - filtEnvLevel) : filtEnvLevel;
  #else
    const float env = filtEnvLevel;
  #endif
    float hz = base;
    const float envScale = params_.envVintageCurve ? 3.2f : 4.0f;
    hz *= std::pow (2.0f, envAmt * (env - 0.35f) * envScale);
    hz *= std::pow (2.0f, lfoAmt * lfo * 0.5f);
    hz *= std::pow (2.0f, keyTrack * noteOffset * 0.25f);
    return juce::jlimit (40.0f, static_cast<float> (sampleRate_ * 0.45), hz);
}

float SynthEngine::synthesizeOsc (const Voice& v, double phase, double subPhase, float blepInc, float subBlepInc, float pwm, double mipPhaseInc) const noexcept
{
    juce::ignoreUnused (blepInc);
    mipPhaseInc = std::clamp (mipPhaseInc, 1.0e-9, 0.49);
    float saw = 0.0f;
    if (params_.dcoSawOn)
    {
        saw = params_.measurementLegacyOsc ? mipOsc_.naiveSaw (static_cast<float> (phase - std::floor (phase)))
                                           : mipOsc_.saw (phase, mipPhaseInc);
    }
    float pulse = 0.0f;
    if (params_.dcoPulseOn)
    {
        const float phaseF = static_cast<float> (phase - std::floor (phase));
        pulse = params_.measurementLegacyOsc ? (phaseF < pwm ? 1.0f : -1.0f)
                                             : mipOsc_.pulsePwm (phase, pwm, mipPhaseInc);
    }
    float osc = 0.0f;
    if (params_.dcoSawOn && params_.dcoPulseOn)
        osc = 0.52f * saw + 0.48f * pulse;
    else if (params_.dcoSawOn)
        osc = saw;
    else if (params_.dcoPulseOn)
        osc = pulse;

    float sub = 0.0f;
    if (params_.dcoSubOn)
    {
        const float subDiv = params_.dcoSubOct == 1 ? 4.0f : 2.0f;
        const float subF = static_cast<float> (subPhase - std::floor (subPhase));
        sub = params_.measurementLegacyOsc
                  ? (subF < 0.5f ? 1.0f : -1.0f) - polyBlep (subF, subBlepInc)
                  : mipOsc_.subSquare (subPhase, mipPhaseInc / static_cast<double> (subDiv));
    }
    const float noiseAmt = smNoise_.getCurrentValue() * 0.0075f;
    const float subMix = smSubLvl_.getCurrentValue() * 0.0038f;
    return osc + sub * subMix + v.noiseLp * noiseAmt;
}

float SynthEngine::advanceLfo() noexcept
{
    if (lfoDelaySamples_ > 0.0f)
    {
        lfoDelaySamples_ -= 1.0f;
        return 0.0f;
    }
    float hz = params_.lfoRate;
    if (params_.lfoBpmSync)
        hz = params_.hostBpm / 60.0f * (params_.lfoRate / 8.0f);
    const float inc = hz / static_cast<float> (sampleRate_);
    lfoPhase_ += inc;
    if (lfoPhase_ > 1.0f)
    {
        lfoPhase_ -= 1.0f;
        if (params_.lfoWaveform == 2)
            lfoRandHold_ = rng_.nextFloat() * 2.0f - 1.0f;
    }
    return lfoValueAtPhase (lfoPhase_);
}

float SynthEngine::renderVoiceSample (Voice& v, float lfo, float smCutoff, float smRes, float smPwm) noexcept
{
    if (! v.ampEnv.isActive() && ! v.keyDown)
    {
        v.note = -1;
        return 0.0f;
    }

    if (params_.measurementBypassFilter)
    {
        static constexpr float kOctaveMul[] = { 0.25f, 0.5f, 1.0f, 2.0f };
        const int octIdx = juce::jlimit (0, 3, params_.dcoOctave);
        const float octaveMul = kOctaveMul[static_cast<std::size_t> (octIdx)];
        const float freq = v.frequency * octaveMul;
        const double inc = static_cast<double> (freq) / sampleRate_;
        v.phase += inc;
        const double subDiv = params_.dcoSubOct == 1 ? 4.0 : 2.0;
        v.subPhase += inc / subDiv;
        const float pwmManual = juce::jlimit (0.05f, 0.95f, smPwm * 0.01f);

        float osc = 0.0f;
        if (params_.dcoSawOn)
        {
            osc = params_.measurementLegacyOsc
                      ? mipOsc_.naiveSaw (static_cast<float> (v.phase - std::floor (v.phase)))
                      : mipOsc_.saw (v.phase, inc);
        }
        if (params_.dcoPulseOn)
        {
            const float pulse = params_.measurementLegacyOsc
                                    ? (static_cast<float> (v.phase - std::floor (v.phase)) < pwmManual ? 1.0f : -1.0f)
                                    : mipOsc_.pulsePwm (v.phase, pwmManual, inc);
            osc = params_.dcoSawOn ? (0.52f * osc + 0.48f * pulse) : pulse;
        }
        if (params_.dcoSubOn)
        {
            const float sub = params_.measurementLegacyOsc
                                  ? (static_cast<float> (v.subPhase - std::floor (v.subPhase)) < 0.5f ? 1.0f : -1.0f)
                                  : mipOsc_.subSquare (v.subPhase, inc / subDiv);
            osc += sub * params_.dcoSubLvl * 0.0038f;
        }

        return osc * 0.11f;
    }

    v.analogDrift.advance (sampleRate_, params_.drift, rng_);

    if (params_.voiceMode == 3 && v.note >= 0)
    {
        const float target = midiNoteToHz (v.note);
        const float glide = juce::jmax (1.0f, params_.glideMs);
        const float coeff = 1.0f - std::exp (-1.0f / (static_cast<float> (sampleRate_) * glide * 0.001f));
        v.frequency += (target - v.frequency) * coeff;
    }

    static constexpr float kOctaveMul[] = { 0.25f, 0.5f, 1.0f, 2.0f };
    const int octIdx = juce::jlimit (0, 3, params_.dcoOctave);
    const float octaveMul = kOctaveMul[static_cast<std::size_t> (octIdx)];
    const float pitchMod = 1.0f + (params_.dcoLfoMod * 0.01f) * lfo * 0.02f;
    const float detuneRatio = std::pow (2.0f, v.detuneCents / 1200.0f);
    const float freq = v.frequency * pitchMod * detuneRatio * v.analogDrift.pitchRatio (params_.drift) * octaveMul;
    const float inc = freq / static_cast<float> (sampleRate_);
    const float subDiv = params_.dcoSubOct == 1 ? 0.25f : 0.5f;

    const float pwmManual = juce::jlimit (0.05f, 0.95f, smPwm * 0.01f);
    const float pwm = params_.pwmSourceLfo
                          ? juce::jlimit (0.05f, 0.95f, 0.5f + lfo * smPwm * 0.004f)
                          : pwmManual;

    const float rawNoise = rng_.nextFloat() * 2.0f - 1.0f;
    v.noiseLp += 0.08f * (rawNoise - v.noiseLp);

    const float filtLevel = v.filtEnv.getNextSample();
    const float cutoff = cutoffHzForVoice (v, filtLevel, lfo, smCutoff);

    const float res = juce::jlimit (0.0f, 1.0f, smRes);

    float drive = 1.0f + smVcfDrive_.getCurrentValue() * 0.04f + res * 0.85f;
    if (res > 0.92f)
        drive = 1.05f;
    int os = filterOversampleFactor();
    if (! params_.measurementDisableAdaptiveFilterOs)
    {
        if (os < 2 && res > 0.58f)
            os = 2;
        if (os < 4 && res > 0.82f)
            os = 4;
    }
    auto& ladder = os >= 4 ? v.ladder4x : (os >= 2 ? v.ladder2x : v.ladder1x);
    const bool snapCoeffs = params_.measurementLegacyVcfCoeffSnap || params_.measurementLegacyFastVcfSmooth;
    ladder.setTargets (cutoff, res, drive, snapCoeffs);

    const float subStep = inc * subDiv / static_cast<float> (os);
    const float phaseStep = inc / static_cast<float> (os);
    float raw = 0.0f;
    float filtered = 0.0f;
    const float blepInc = phaseStep;
    const float subBlepInc = subStep;
    const float excitation = 1.0e-6f * (rng_.nextFloat() * 2.0f - 1.0f);
    for (int sub = 0; sub < os; ++sub)
    {
            v.phase += static_cast<double> (phaseStep);
            v.phase -= std::floor (v.phase);
            v.subPhase += static_cast<double> (subStep);
            v.subPhase -= std::floor (v.subPhase);
        const double mipInc = static_cast<double> (freq) / sampleRate_;
        raw = synthesizeOsc (v, v.phase, v.subPhase, blepInc, subBlepInc, pwm, mipInc);
        filtered = ladder.process (raw, excitation);
    }
    v.lastOscSample = raw;

    const float gateOrEnv = params_.vcaGateMode
                                ? (v.keyDown ? 1.0f : 0.0f)
                                : v.ampEnv.getNextSample();
    const bool filterOnly = ! params_.dcoSawOn && ! params_.dcoPulseOn && ! params_.dcoSubOn;
    const float voiceTrim = filterOnly ? (0.22f + res * 0.18f) : 0.105f;
    float out = filtered * gateOrEnv * voiceTrim;
    return out;
}

void SynthEngine::render (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) noexcept
{
    juce::ScopedNoDenormals noDenormals;
    handleMidi (midi);

    if (params_.diagTestTone)
    {
        diagTone_.setEnabled (true);
        diagTone_.setFrequencyHz (params_.diagToneFreqHz);
        const float gain = juce::Decibels::decibelsToGain (params_.masterGainDb);
        masterGain_.setTargetValue (gain);
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            auto* data = buffer.getWritePointer (ch);
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                data[i] = diagTone_.processSample() * masterGain_.getNextValue();
        }
        return;
    }

    diagTone_.setEnabled (false);
    const float gain = juce::Decibels::decibelsToGain (params_.masterGainDb);
    masterGain_.setTargetValue (gain);

    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    auto* left = buffer.getWritePointer (0);
    float* right = numCh > 1 ? buffer.getWritePointer (1) : left;

    float blockPeak = 0.0f;
  #if ! JUCE_MINGW
    const float ceiling = juce::Decibels::decibelsToGain (-0.5f);
  #else
    const float ceiling = 0.9441f;
  #endif

    float dcAccumulator = 0.0f;
    const float dcCoeff = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 18.0f / static_cast<float> (sampleRate_));

    const bool dryOscMeasure = params_.measurementBypassFilter;

    if (! dryOscMeasure && hpfActiveMode_ > 0 && ! params_.measurementLegacyHpfCoeffSnap)
    {
        hpfCoefHzTarget_ = hpfHzForMode (hpfActiveMode_, sampleRate_);
        const float blockSlew = 1.0f - std::pow (1.0f - hpfCoefSlew_, static_cast<float> (juce::jmax (1, numSamples)));
        hpfCoefHz_ += blockSlew * (hpfCoefHzTarget_ - hpfCoefHz_);
        applyHpfCoefficients (hpfCoefHz_);
    }

    for (int i = 0; i < numSamples; ++i)
    {
        const float smCutoff = smFilterCutoff_.getNextValue();
        const float smRes = smFilterRes_.getNextValue();
        const float smPwm = smPwm_.getNextValue();
        smSubLvl_.getNextValue();
        smNoise_.getNextValue();
        smVcfDrive_.getNextValue();

        const float lfo = advanceLfo();
        float mix = 0.0f;
        for (auto& v : voices_)
            mix += renderVoiceSample (v, lfo, smCutoff, smRes, smPwm);

        if (dryOscMeasure)
        {
            masterGain_.getNextValue();
            left[i] = mix;
            if (numCh > 1)
                right[i] = mix;
            blockPeak = juce::jmax (blockPeak, std::abs (mix));
            continue;
        }

        const float width = juce::jlimit (0.0f, 2.0f, params_.width * 0.01f);
        float l = mix * (1.0f - 0.15f * width);
        float r = mix * (1.0f + 0.15f * width);
        chorus_.process (l, r, params_.chorusMode);
        if (params_.chorusHiss)
        {
            const float hiss = (rng_.nextFloat() * 2.0f - 1.0f) * 0.00015f;
            l += hiss;
            r += hiss;
        }

        if (! params_.measurementLegacyHpfCoeffSnap)
            hpfMix_ += hpfMixSlew_ * (hpfMixTarget_ - hpfMix_);
        else
            hpfMix_ = hpfMixTarget_;

        if (hpfActiveMode_ > 0 && hpfMix_ > 1.0e-5f)
        {
            if (params_.measurementLegacyHpfCoeffSnap)
                applyHpfCoefficients (hpfHzForMode (hpfActiveMode_, sampleRate_));
            const float wetL = hpfL_.processSample (l);
            const float wetR = hpfR_.processSample (r);
            l = l * (1.0f - hpfMix_) + wetL * hpfMix_;
            r = r * (1.0f - hpfMix_) + wetR * hpfMix_;
        }
        else if (hpfActiveMode_ > 0 && hpfMixTarget_ <= 0.0f && hpfMix_ <= 1.0e-5f)
            hpfActiveMode_ = 0;

        dcAccumulator += dcCoeff * (l - dcAccumulator);
        l -= dcAccumulator * 0.35f;
        r -= dcAccumulator * 0.35f;

        const float g = masterGain_.getNextValue();
        left[i] = l * g;
        if (numCh > 1)
            right[i] = r * g;

        blockPeak = juce::jmax (blockPeak, std::abs (left[i]));
        if (numCh > 1)
            blockPeak = juce::jmax (blockPeak, std::abs (right[i]));
    }

    peakHold_ = blockPeak;
    if (! dryOscMeasure && blockPeak > ceiling)
    {
        const float trim = ceiling / (blockPeak + 1.0e-12f);
        for (int i = 0; i < numSamples; ++i)
        {
            left[i] *= trim;
            if (numCh > 1)
                right[i] *= trim;
        }
        peakHold_ = blockPeak * trim;
    }
}
} // namespace junovax::dsp