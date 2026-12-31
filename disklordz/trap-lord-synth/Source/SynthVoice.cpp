#include "SynthVoice.h"

namespace
{
float hashNoise (double& seed)
{
    seed = seed * 1103515245. + 12345.;
    return float (std::fmod (std::abs (std::sin (seed)), 1.)) * 2.f - 1.f;
}

float naiveWavetableMorph (double phase, float morph)
{
    const float m = juce::jlimit (0.f, 1.f, morph);
    const float sine = std::sin (float (juce::MathConstants<double>::twoPi * phase));
    const float saw = float (2. * phase - 1.);
    const float tri = 1.f - 4.f * std::abs (float (phase) - 0.5f);
    const float sq = phase < 0.5 ? 1.f : -1.f;
    const float a = juce::jmap (m, 0.f, 0.33f, sine, saw);
    const float b = juce::jmap (m, 0.33f, 0.66f, saw, tri);
    const float c = juce::jmap (m, 0.66f, 1.f, tri, sq);
    if (m < 0.33f)
        return a;
    if (m < 0.66f)
        return b;
    return c;
}
} // namespace

void TrapVoice::prepare (double sr)
{
    sampleRate = sr;
    env.setSampleRate (sr);
    juce::dsp::ProcessSpec spec { sr, 512, 1 };
    svf.prepare (spec);
    svf.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    filterTypeApplied = 0;
    for (auto& f : formants)
    {
        f.prepare (spec);
        f.setType (juce::dsp::StateVariableTPTFilterType::bandpass);
    }
    combWrite = 0;
    std::fill (std::begin (combBuf), std::end (combBuf), 0.f);
    reset();
}

void TrapVoice::reset()
{
    env.reset();
    phase = phase2 = phase3 = phase4 = subPhase = modPhase = 0.;
    carrierPhase = syncPhase = 0.;
    lfoPhase = 0.;
    vibratoPhase = 0.;
    fastReleaseGain = 1.f;
    pitchEnv = 0.f;
    modWheel01 = 0.f;
    svf.reset();
    ladderZ1 = ladderZ2 = ladderZ3 = ladderZ4 = 0.f;
    for (auto& f : formants)
        f.reset();
    filterCutoffHeldHz = 7000.f;
    logCutoffGlideStart = logCutoffGlideDest = std::log (7000.f);
    cutoffGlideTotalSamples = 1;
    cutoffGlideElapsedSamples = 0;
    filterResHeld = 0.55f;
}

float TrapVoice::glideResonanceToward (float target) noexcept
{
    const float tgt = juce::jlimit (0.f, 1.f, target);
    const float alpha = sampleRate > 0.f ? 1.f - float (std::exp (-1. / (0.0045 * sampleRate))) : 1.f;
    filterResHeld += alpha * (tgt - filterResHeld);
    return filterResHeld;
}

float TrapVoice::pluckOnsetAmount() const noexcept
{
    if (patch.engine != 21)
        return 0.f;
    const float atkW = juce::jlimit (0.f, 1.f, (0.0036f - patch.attack) / 0.0036f);
    const float drvW = juce::jlimit (0.f, 1.f, (patch.driveBase - 1.7f) / 1.2f);
    return atkW * drvW;
}

float TrapVoice::pitchTrackedCutoff (float baseHz) const
{
    const float semitones = float (midiNote - 60);
    const bool bassEngine = patch.engine == 4 || patch.engine == 22;
    const float amount = bassEngine ? juce::jlimit (0.2f, 0.55f, patch.keyTrack * 0.45f) : 1.f;
    const float fromPatch = baseHz * std::pow (2.f, semitones * amount / 12.f);
    const float fundHz = float (juce::MidiMessage::getMidiNoteInHertz (midiNote));
    const float minBrightHz = fundHz * (bassEngine ? 1.6f : 4.2f);
    return juce::jlimit (20.f, float (sampleRate * .45f), juce::jmax (fromPatch, minBrightHz));
}

void TrapVoice::seedPhases()
{
    phase2 = wrap (phase + 0.37);
    phase3 = wrap (phase + 0.71);
    phase4 = wrap (phase + 0.11);
    carrierPhase = phase;
    syncPhase = 0.;
    subPhase = 0.;
    modPhase = 0.;
    voiceDrift = float ((midiNote % 7) * 0.0013 - 0.003);
}

float TrapVoice::dcBlockSample (float x, float& zIn, float& zOut)
{
    constexpr float kR = 0.9958f;
    const float y = x - zIn + kR * zOut;
    zIn = x;
    zOut = y;
    return y;
}

void TrapVoice::setPatch (const TrapPatch& p)
{
    patch = p;
    applyPostLfoHpf = p.swellDepth > 0.06f;
    juce::ADSR::Parameters e;
    e.attack = p.attack;
    e.decay = p.decay;
    e.sustain = p.sustain;
    e.release = p.release;
    env.setParameters (e);
    const int ft = juce::jlimit (0, 5, p.filterType);
    if (ft != filterTypeApplied)
    {
        filterTypeApplied = ft;
        if (ft < 3)
        {
            const auto t = ft == 1 ? juce::dsp::StateVariableTPTFilterType::highpass
                       : ft == 2 ? juce::dsp::StateVariableTPTFilterType::bandpass
                                 : juce::dsp::StateVariableTPTFilterType::lowpass;
            svf.setType (t);
        }
    }
    pitchDecay = patch.pitchEnvDecaySec > 0.001f ? std::exp (-1. / (patch.pitchEnvDecaySec * sampleRate)) : 0.;
}

void TrapVoice::setSamples (std::shared_ptr<const std::vector<TrapSamplePtr>> bank)
{
    samples = std::move (bank);
}

bool TrapVoice::canPlaySound (juce::SynthesiserSound* sound)
{
    return dynamic_cast<TrapSound*> (sound) != nullptr;
}

void TrapVoice::startNote (int note, float vel, juce::SynthesiserSound*, int wheel)
{
    velocity = juce::jlimit (0.f, 1.f, vel);
    const double newFreq = juce::MidiMessage::getMidiNoteInHertz (note);
    midiNote = note;
    frequency = newFreq;
    targetFreq = newFreq;
    glideFreq = newFreq;
    pluckOnsetAmt = pluckOnsetAmount();
    if (patch.engine == 4 || patch.engine == 22)
        phase = 0.;
    else if (pluckOnsetAmt > 0.1f)
        phase = 0.;
    seedPhases();
    fastReleaseGain = 1.f;
    dcBlockIn = dcBlockOut = 0.f;
    pitchEnv = patch.pitchEnvSemi > 0.01f ? 1.f : 0.f;
    activeSample.reset();
    noiseSeed = note * 13.17 + vel * 991.0;
    driveOsPrev = 0.f;
    const bool bassEngine = patch.engine == 4 || patch.engine == 22;
    const float pluckScale = juce::jmin (1.f, pluckOnsetAmt * 3.4f);
    driveDeclickSamples = bassEngine ? juce::jmax (1, int (std::round (sampleRate * 0.0055))) : 1;
    driveDeclickCounter = 0;
    noiseOnsetSamples = bassEngine ? juce::jmax (1, int (std::round (sampleRate * 0.004))) : 1;
    noiseOnsetCounter = 0;
    filterOnsetSamples = bassEngine ? juce::jmax (1, int (std::round (sampleRate * 0.006)))
                         : patch.engine == 21 && pluckOnsetAmt > 0.0001f
                               ? juce::jmax (1, int (std::round (sampleRate * 0.0035f * pluckScale)))
                               : 1;
    filterOnsetCounter = 0;
    onsetBlendSamples = patch.engine == 21 && pluckOnsetAmt > 0.0001f
                            ? juce::jmax (1, int (std::round (sampleRate * 0.001f * pluckScale)))
                            : 1;
    onsetBlendCounter = 0;
    pluckBrightSamples = patch.engine == 21 && pluckOnsetAmt > 0.0001f
                             ? juce::jmax (1, int (std::round (sampleRate * 0.0065f * pluckScale)))
                             : 1;
    pluckBrightCounter = 0;
    if (bassEngine || (patch.engine == 21 && pluckOnsetAmt > 0.1f))
    {
        ladderZ1 = ladderZ2 = ladderZ3 = ladderZ4 = 0.f;
        svf.reset();
    }
    morphAaLp = 0.f;
    filterCutoffHeldHz = pitchTrackedCutoff (patch.cutoff);
    filterResHeld = patch.resonance;
    pitchWheelMoved (wheel);
    env.noteOn();
}

void TrapVoice::stopNote (float, bool allowTailOff)
{
    if (! allowTailOff)
    {
        juce::ADSR::Parameters quick;
        quick.attack = patch.attack;
        quick.decay = patch.decay;
        quick.sustain = patch.sustain;
        quick.release = juce::jmin (patch.release, 0.006f);
        env.setParameters (quick);
        fastReleaseGain = 1.f;
    }
  else
        setPatch (patch);
    env.noteOff();
}

void TrapVoice::pitchWheelMoved (int v)
{
    bend = std::pow (2., (v - 8192.) / 8192. * 2. / 12.);
}

void TrapVoice::controllerMoved (int cc, int value)
{
    if (cc == 1)
        modWheel01 = juce::jlimit (0.f, 1.f, value / 127.f);
}

double TrapVoice::wrap (double p)
{
    return p - std::floor (p);
}

float TrapVoice::triangle (float p)
{
    return 1.f - 4.f * std::abs (p - .5f);
}

float TrapVoice::polyBlep (double phase, double dt)
{
    if (dt <= 0.)
        return 0.f;
    if (phase < dt)
    {
        const double x = phase / dt;
        return float (x + x - x * x - 1.);
    }
    if (phase > 1. - dt)
    {
        const double x = (phase - 1.) / dt;
        return float (x * x + x + x + 1.);
    }
    return 0.f;
}

float TrapVoice::blepSaw (double ph, double dt)
{
    const double naive = 2. * ph - 1.;
    return float (naive - (double) polyBlep (ph, dt) + (double) polyBlep (wrap (ph + dt), dt));
}

float TrapVoice::blepPulse (double ph, double dt, float width)
{
    const float w = juce::jlimit (0.05f, 0.95f, width);
    const double naive = ph < w ? 1. : -1.;
    float out = float (naive);
    out -= polyBlep (ph, dt);
    out += polyBlep (wrap (ph - w), dt);
    return out;
}

float TrapVoice::blepTriangle (double ph, double dt)
{
    juce::ignoreUnused (dt);
    return float (2.0 * std::asin (std::sin (tau * ph)) / juce::MathConstants<double>::pi);
}

float TrapVoice::wavetableMorph (double ph, double dt, float morph, double rateStep)
{
    const double audioRate = rateStep > 0. ? rateStep : dt;
    if (audioRate <= 0.031)
        return naiveWavetableMorph (ph, morph);
    const float m = juce::jlimit (0.f, 1.f, morph);
    const float sine = std::sin (float (tau * ph));
    const float saw = blepSaw (ph, dt);
    const float tri = blepTriangle (ph, dt);
    const float sq = blepPulse (ph, dt, 0.5f);
    const float a = juce::jmap (m, 0.f, 0.33f, sine, saw);
    const float b = juce::jmap (m, 0.33f, 0.66f, saw, tri);
    const float c = juce::jmap (m, 0.66f, 1.f, tri, sq);
    if (m < 0.33f)
        return a;
    if (m < 0.66f)
        return b;
    return c;
}

float TrapVoice::saturateDrive (float x)
{
    const float d = juce::jmax (0.01f, patch.drive);
    const float norm = std::max (.001f, std::tanh (d));
    const bool bassEngine = patch.engine == 4 || patch.engine == 22;
    const bool useOversample = bassEngine ? d >= 2.4f
                                          : (patch.engine == 7 && d >= 3.15f && midiNote >= 86)
                                         || (d >= 3.0f && midiNote >= 84);

    if (! useOversample)
        return std::tanh (x * d) / norm;

    const auto sat = [&] (float s) { return std::tanh (s * d) / norm; };
    const float mid = 0.5f * (driveOsPrev + x);
    const float y = 0.5f * (sat (mid) + sat (x));
    driveOsPrev = x;
    return y;
}

float TrapVoice::ladderStep (float in, float& z1, float& z2, float& z3, float& z4, float g)
{
    const float fb = juce::jlimit (0.f, 3.8f, g);
    float x = in - z4 * fb * 0.25f;
    z1 += g * (std::tanh (x) - z1);
    z2 += g * (std::tanh (z1) - z2);
    z3 += g * (std::tanh (z2) - z3);
    z4 += g * (std::tanh (z3) - z4);
    return z4;
}

float TrapVoice::synthesizeEngine (int engine, double basePhase, double step, float morph, float pluckBrightBlend)
{
    const double ph = basePhase;
    switch (engine)
    {
        case 0: // supersaw
        {
            const bool os2 = step > 0.034;
            const double dStep = os2 ? step * 0.5 : step;
            float sum = 0.f;
            const int voices = juce::jmax (1, patch.unisonVoices);
            for (int u = 0; u < voices; ++u)
            {
                const float det = (float (u) - (voices - 1) * 0.5f) * patch.detune * 0.025f;
                const double voiceStep = dStep * std::pow (2., det / 1200.);
                const double offset = u * 0.019;
                if (! os2)
                {
                    sum += blepSaw (wrap (ph + offset), voiceStep);
                    continue;
                }
                const double ph0 = wrap (ph + offset);
                const double ph1 = wrap (ph0 + voiceStep);
                sum += 0.5f * (blepSaw (ph0, voiceStep) + blepSaw (ph1, voiceStep));
            }
            return sum / float (voices);
        }
        case 1: // organ drawbars
            return 0.5f * std::sin (tau * ph) + 0.3f * std::sin (tau * ph * 2.02) + 0.15f * std::sin (tau * ph * 3.98)
                 + 0.08f * std::sin (tau * ph * 5.01) + 0.06f * std::sin (tau * ph * 7.97);
        case 2: // string stack
            return 0.38f * blepSaw (ph, step) + 0.32f * blepSaw (wrap (ph + 0.11), step * 1.002)
                 + 0.22f * std::sin (tau * ph) + 0.08f * triangle (float (ph));
        case 3: // FM 2-op bell
        {
            const double mod = std::sin (tau * ph * patch.fmRatio + patch.fmIndex * std::sin (tau * ph));
            return float (mod * std::sin (tau * ph * 2.));
        }
        case 4: // sub / 808
            return 0.82f * std::sin (tau * ph) + 0.12f * blepPulse (ph, step, juce::jlimit (0.08f, 0.22f, morph));
        case 5: // choir vowel stack
            return 0.4f * std::sin (tau * ph) + 0.35f * std::sin (tau * ph * 2.01) + 0.18f * std::sin (tau * ph * 3.03)
                 + 0.07f * std::sin (tau * ph * 4.97);
        case 6: // hard sync lead
        {
            syncPhase = wrap (syncPhase + step * (patch.fmRatio + 1.5));
            if (syncPhase >= 1.)
                syncPhase -= 1.;
            carrierPhase = wrap (carrierPhase + step * (patch.fmRatio * 0.35 + 1.));
            const float syncGate = syncPhase < 0.92 ? 1.f : 0.f;
            return blepSaw (carrierPhase, step) * syncGate;
        }
        case 7: // wavetable morph (synth only)
        {
            const auto morphAt = [&] (double p, double st) { return wavetableMorph (p, st, morph, step); };
            if (step <= 0.032)
                return morphAt (ph, step);
            const double q = step * 0.25;
            double p = ph;
            float acc = 0.f;
            for (int i = 0; i < 4; ++i)
            {
                acc += morphAt (p, q);
                p = wrap (p + q);
            }
            return acc * 0.25f;
        }
        case 8:
        {
            const float pw = juce::jlimit (0.12f, 0.88f, morph);
            return blepPulse (ph, step, pw);
        }
        case 9: // EP tine
            return 0.45f * std::sin (tau * ph + 2.2f * std::sin (tau * ph * 3.2)) + 0.35f * std::sin (tau * ph * 2.)
                 + 0.12f * blepSaw (wrap (ph + 0.5), step * 2.);
        case 10: // harsh FM
            return float (std::sin (tau * ph * 1.17 + 5.2f * std::sin (tau * ph * patch.fmRatio))
                        + 0.4f * std::sin (tau * ph * 3.91));
        case 11: // ring mod
        {
            const float car = std::sin (tau * ph);
            const float mod = std::sin (tau * ph * (patch.fmRatio + 2.5));
            return car * mod * (0.2f + patch.ringModDepth);
        }
        case 12: // noise pad body
            return wavetableMorph (ph, step, morph, step) * (1.f - patch.noiseMix) + hashNoise (noiseSeed) * patch.noiseMix;
        case 13: // 4-op FM shimmer
        {
            const double m1 = std::sin (tau * ph * 1.0);
            const double m2 = std::sin (tau * ph * patch.fmRatio + patch.fmIndex * m1);
            const double m3 = std::sin (tau * ph * (patch.fmRatio * 1.7) + 1.5 * m2);
            return float (std::sin (tau * ph * 2.9 + m3 + 0.6 * m2));
        }
        case 14: // comb resonant bow
            return 0.55f * std::sin (tau * ph) + 0.35f * triangle (float (ph)) + patch.noiseMix * 0.15f;
        case 15: // airy triangle pad
            return 0.62f * triangle (float (ph)) + 0.28f * std::sin (tau * ph * 0.5f);
        case 16: // brass
            return 0.72f * blepSaw (ph, step) + 0.28f * std::sin (tau * ph);
        case 17: // soft PWM keys
            return 0.5f * blepPulse (ph, step, morph) + 0.35f * std::sin (tau * ph);
        case 18: // digital wave keys
            return wavetableMorph (wrap (ph * 1.003), step * 1.003, juce::jlimit (0.15f, 0.85f, morph * 1.1f), step * 1.003);
        case 19: // bowed noise
            return 0.35f * hashNoise (noiseSeed) + 0.45f * blepSaw (ph, step) + 0.2f * std::sin (tau * ph);
        case 20: // swell bed (low fundamentals + drift)
            return 0.5f * std::sin (tau * ph * 0.5) + 0.3f * std::sin (tau * ph) + 0.2f * triangle (float (ph * 0.25));
        case 21: // pluck keys
        {
            const float legacy = 0.55f * std::sin (tau * ph + patch.fmIndex * std::sin (tau * ph * 5.))
                               + 0.35f * wavetableMorph (ph, step, morph, step);
            const float b = juce::jlimit (0.f, 1.f, pluckBrightBlend);
            if (b <= 0.0001f)
                return legacy;
            const float bright = 0.55f * std::sin (tau * ph + patch.fmIndex * b * std::sin (tau * ph * 5.))
                               + 0.35f * wavetableMorph (ph, step, morph, step) * b;
            return std::sin (tau * ph) * (1.f - b) + bright * b;
        }
        case 22: // distorted 808
        {
            float noiseAmt = 0.08f;
            if (noiseOnsetCounter < noiseOnsetSamples)
            {
                noiseAmt *= float (noiseOnsetCounter) / float (noiseOnsetSamples);
                ++noiseOnsetCounter;
            }
            return 0.9f * std::sin (tau * ph) + noiseAmt * hashNoise (noiseSeed)
                 + 0.02f * blepPulse (ph, step, 0.12f);
        }
        case 23: // impact noise burst
            return 0.7f * hashNoise (noiseSeed) + 0.3f * std::sin (tau * ph * (5.f + patch.fmRatio));
        default:
            return std::sin (tau * ph);
    }
}

float TrapVoice::applyFilter (float x, float cutoffHz, float res)
{
    const float sr = float (sampleRate);
    cutoffHz = juce::jlimit (20.f, sr * 0.45f, cutoffHz);
    const float q = juce::jlimit (0.5f, 1.4f, 0.5f + res * 0.95f);

    switch (filterTypeApplied)
    {
        case 0:
        case 1:
        case 2:
            svf.setCutoffFrequency (cutoffHz);
            svf.setResonance (q);
            return svf.processSample (0, x);
        case 3: // ladder
        {
            const float g = juce::jlimit (0.01f, 0.85f, cutoffHz / (sr * 0.5f));
            return ladderStep (x, ladderZ1, ladderZ2, ladderZ3, ladderZ4, g * (1.f + res));
        }
        case 4: // comb
        {
            const float minCut = (patch.engine == 4 || patch.engine == 22) ? 40.f : 140.f;
            const int delay = juce::jlimit (8, 4000, int (sr / juce::jmax (minCut, cutoffHz)));
            int idx = combWrite - delay;
            if (idx < 0)
                idx += int (std::size (combBuf));
            const float delayed = combBuf[size_t (idx)];
            const float fb = juce::jlimit (0.1f, 0.72f, res);
            const float y = x + delayed * fb;
            combBuf[size_t (combWrite)] = y;
            combWrite = (combWrite + 1) % int (std::size (combBuf));
            return y;
        }
        case 5: // formant triple
        {
            const float base = cutoffHz;
            const float freqs[3] = { base * 0.75f, base * 1.25f, base * 2.2f };
            float sum = 0.f;
            int fi = 0;
            for (auto& f : formants)
            {
                f.setCutoffFrequency (juce::jlimit (80.f, sr * 0.45f, freqs[fi++]));
                f.setResonance (q);
                sum += f.processSample (0, x);
            }
            return sum / 3.f;
        }
        default:
            return x;
    }
}

void TrapVoice::renderNextBlock (juce::AudioBuffer<float>& out, int start, int n)
{
    if (! isVoiceActive())
        return;

    const float blockTargetCutoff = pitchTrackedCutoff (patch.cutoff);
    if (! std::isfinite (blockTargetCutoff))
        return;

    float logCut = std::log (juce::jmax (20.f, filterCutoffHeldHz));
    const float logTarget = std::log (juce::jmax (20.f, blockTargetCutoff));
    if (std::abs (logTarget - logCutoffGlideDest) > 1.e-5f)
    {
        logCutoffGlideStart = logCut;
        logCutoffGlideDest = logTarget;
        cutoffGlideElapsedSamples = 0;
        cutoffGlideTotalSamples = sampleRate > 0.0 ? juce::jmax (1, int (0.010 * sampleRate)) : 1;
    }
    const bool completeGlideThisBlock = n >= 256;
    const float logStepThisBlock = completeGlideThisBlock && n > 0
                                       ? (logTarget - logCut) / float (n)
                                       : 0.f;

    const double portAlpha = patch.portamentoSec > 0.001f ? std::exp (-1. / (patch.portamentoSec * sampleRate)) : 0.;

    for (int i = 0; i < n; ++i)
    {
        if (portAlpha > 0.)
            glideFreq = glideFreq * portAlpha + targetFreq * (1. - portAlpha);
        else
            glideFreq = targetFreq;

        const double pitchMod = pitchEnv > 0.0001f ? std::pow (2., (patch.pitchEnvSemi * pitchEnv) / 12.) : 1.;
        if (pitchEnv > 0.0001f)
            pitchEnv *= float (pitchDecay);

        const double vibrato = patch.vibratoDepth > 0.001f
                                 ? std::pow (2., patch.vibratoDepth * std::sin (tau * vibratoPhase) / 12.)
                                 : 1.;
        vibratoPhase += patch.vibratoRate / sampleRate;
        if (vibratoPhase > 1.)
            vibratoPhase -= 1.;

        lfoPhase += (0.35 + patch.oscMorph * 1.1) / sampleRate;
        if (lfoPhase > 1.)
            lfoPhase -= 1.;
        const float lfo = std::sin (float (tau * lfoPhase));

        const double baseFreq = glideFreq * bend * pitchMod * vibrato;
        const double step = juce::jlimit (1e-9, 0.5, baseFreq / sampleRate);
        const float morph = juce::jlimit (0.05f, 0.95f, patch.oscMorph + 0.22f * lfo * patch.swellDepth);

        if (completeGlideThisBlock)
            logCut += logStepThisBlock;
        else if (cutoffGlideElapsedSamples < cutoffGlideTotalSamples)
        {
            ++cutoffGlideElapsedSamples;
            const float t = float (cutoffGlideElapsedSamples)
                          / float (juce::jmax (1, cutoffGlideTotalSamples));
            const float s = t * t * (3.f - 2.f * t);
            logCut = logCutoffGlideStart + (logCutoffGlideDest - logCutoffGlideStart) * s;
        }
        else
            logCut = logCutoffGlideDest;
        const float glideCutoffHz = std::exp (logCut);

        const float swellAmt = patch.swellDepth * (0.15f + 0.85f * modWheel01);
        float dynamicCutoff = juce::jlimit (20.f, float (sampleRate * .45f),
                                            glideCutoffHz * juce::jmap (swellAmt, 0.f, 1.f, 0.42f, 1.65f));
        dynamicCutoff *= 1.f + 0.42f * lfo * (patch.swellDepth + 0.08f);

        const int eng = juce::jlimit (0, 23, patch.engine);
        float pluckBright = 0.f;
        if (patch.engine == 21 && pluckBrightSamples > 1 && pluckBrightCounter < pluckBrightSamples)
        {
            const float t = float (pluckBrightCounter + 1) / float (pluckBrightSamples);
            pluckBright = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
            ++pluckBrightCounter;
        }
        float x = synthesizeEngine (eng, phase, step, morph, pluckBright);
        if ((patch.engine == 7 || patch.engine == 0) && step > 0.032)
        {
            const float fc = patch.engine == 7
                                 ? juce::jmin (9200.f, float (glideFreq) * 6.4f)
                                 : juce::jmin (12800.f, float (glideFreq) * 11.f);
            const float c = float (1. - std::exp (-tau * fc / sampleRate));
            morphAaLp += c * (x - morphAaLp);
            x = morphAaLp;
        }
        if (patch.engine != 4 && patch.engine != 22)
            x += voiceDrift * std::sin (float (tau * phase * 1.3));

        phase = wrap (phase + step);
        phase2 = wrap (phase2 + step * 1.0023);
        phase3 = wrap (phase3 + step * 0.9971);
        noiseSeed += 17.31;

        const float res = glideResonanceToward (patch.resonance);
        float filtered = applyFilter (std::isfinite (x) ? x : 0.f, dynamicCutoff, res);
        if (filterOnsetSamples > 1 && filterOnsetCounter < filterOnsetSamples)
        {
            const float t = float (filterOnsetCounter) / float (filterOnsetSamples);
            const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
            filtered = x * (1.f - w) + filtered * w;
            ++filterOnsetCounter;
        }
        float driveIn = filtered;
        if (driveDeclickSamples > 1 && driveDeclickCounter < driveDeclickSamples)
        {
            const float t = float (driveDeclickCounter) / float (driveDeclickSamples);
            driveIn *= 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
            ++driveDeclickCounter;
        }
        float onsetGain = 1.f;
        if (onsetBlendSamples > 1 && onsetBlendCounter < onsetBlendSamples)
        {
            const float t = float (onsetBlendCounter + 1) / float (onsetBlendSamples);
            onsetGain = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
            ++onsetBlendCounter;
        }

        const float envAmp = env.getNextSample();
        const float swellGain = 1.f + swellAmt * (0.35f + 0.55f * envAmp);
        float y = saturateDrive (driveIn) * envAmp * velocity * patch.gain * swellGain * onsetGain;
        if (! std::isfinite (y))
            y = 0.f;

        if (patch.engine == 4 || patch.engine == 22)
            y = dcBlockSample (y, dcBlockIn, dcBlockOut);
        else if (applyPostLfoHpf)
            y = dcBlockSample (y, dcBlockIn, dcBlockOut);

        if (fastReleaseGain < 1.f)
        {
            fastReleaseGain *= 0.992f;
            y *= fastReleaseGain;
        }

        const float width = juce::jlimit (0.f, 0.45f, patch.detune * 0.015f + patch.noiseMix * 0.12f);
        const float panL = 1.f - width * (0.5f + 0.5f * std::sin (float (tau * phase)));
        const float panR = 1.f + width * (0.5f + 0.5f * std::cos (float (tau * phase)));

        if (out.getNumChannels() >= 2)
        {
            out.addSample (0, start + i, y * panL);
            out.addSample (1, start + i, y * panR);
        }
        else
            out.addSample (0, start + i, y);
    }

    filterCutoffHeldHz = completeGlideThisBlock ? blockTargetCutoff : std::exp (logCut);

    if (! env.isActive())
        clearCurrentNote();
}
