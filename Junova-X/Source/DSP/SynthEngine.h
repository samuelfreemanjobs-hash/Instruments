#pragma once

#include "BbdChorus.h"
#include "DiagTone.h"
#include "ExpAdsr.h"
#include "OctaveMipSawBank.h"
#include "VoiceAnalogDrift.h"
#include "ZdfMoogLadder.h"

#include <JuceHeader.h>
#include <array>

namespace junovax::dsp
{
struct RuntimeParams
{
    float masterGainDb = 0.0f;

    float ampAttack = 0.01f;
    float ampDecay = 0.2f;
    float ampSustain = 0.75f;
    float ampRelease = 0.4f;

    float filtAttack = 0.005f;
    float filtDecay = 0.35f;
    float filtSustain = 0.4f;
    float filtRelease = 0.5f;

    float filterCutoff = 0.65f;
    float filterRes = 0.15f;
    int hpfMode = 0;

    int chorusMode = 0;
    bool chorusHiss = true;
    int voiceMode = 0;

    int lfoWaveform = 0;
    float lfoRate = 4.2f;
    float lfoDelay = 0.15f;
    bool lfoBpmSync = false;
    float glideMs = 12.0f;

    int dcoOctave = 1;
    bool dcoPulseOn = true;
    bool dcoSawOn = true;
    bool dcoSubOn = true;
    float dcoLfoMod = 30.0f;
    float dcoPwm = 65.0f;
    bool pwmSourceLfo = true;
    float dcoSubLvl = 80.0f;
    int dcoSubOct = 0;
    float dcoNoise = 10.0f;

    float vcfEnv = 55.0f;
    float vcfLfo = 33.0f;
    float vcfKey = 85.0f;
    bool vcfEnvInv = false;
    float vcfDrive = 35.0f;

    bool vcaGateMode = false;
    bool envVintageCurve = true;

    float drift = 14.0f;
    float detune = 6.0f;
    float width = 100.0f;

    int oversampleMode = 1;

    bool arpEnabled = false;
    int arpDirection = 0;
    float arpRange = 2.0f;
    float arpRate = 0.25f;
    bool arpLatch = false;

    float hostBpm = 120.0f;

    bool diagTestTone = false;
    float diagToneFreqHz = 440.0f;

    bool measurementLegacyOsc = false;
    bool measurementBypassFilter = false;
    int measurementOsFactor = 0;
    /** When true, use oldest-voice hard steal without de-click (elite A/B only). */
    bool measurementLegacyVoiceSteal = false;
    /** Elite A/B: reproduce #159 smart-steal regression (newest voiceAge tie-break). */
    bool measurementPr159VoiceStealRegression = false;
    /** Elite A/B: zero ladder state on every same-note retrigger (pre-fix click regression). */
    bool measurementLegacyRetriggerFilterReset = false;
    bool measurementDisableAdaptiveFilterOs = false;
    /** Elite A/B: restart amp ADSR on every same-note retrigger (pre-pass-4 legato). */
    bool measurementLegacyAmpRetrigger = false;
    /** Elite A/B: old legato that skipped stages / jumped to sustain (pass-4 regression). */
    bool measurementLegacyLegatoSkipStages = false;
    /** Elite A/B: instant master HPF coefficient step (click regression). */
    bool measurementLegacyHpfCoeffSnap = false;
    /** Elite A/B: clear HPF mode immediately on bypass (pass #6 PR245 bypass-click bug). */
    bool measurementLegacyHpfBypassSnap = false;
    /** Elite A/B: snap Moog ladder coefficients each target update (zipper regression). */
    bool measurementLegacyVcfCoeffSnap = false;
    /** Elite A/B: snap VCF norm params (no 8 ms smoother) — block-rate zipper regression. */
    bool measurementLegacyVcfParamSnap = false;
    /** Elite A/B: 28 ms VCF smoother (pass-4 bandwidth regression reference). */
    bool measurementLegacySlowVcfSmooth = false;
    /** @deprecated Alias for measurementLegacyVcfCoeffSnap in elite harness only. */
    bool measurementLegacyFastVcfSmooth = false;
    /** Elite A/B: #218 BBD chorus (fixed 0.14/0.06 coeffs, shared dual-tap wet state). */
    bool measurementLegacyChorus = false;
    /** Elite A/B: full-rate legato re-attack (pre pass-6 choke bump). */
    bool measurementLegacyLegatoAmpPunch = false;
    /** Elite A/B: retrigger filter ADSR on held same-note legato (pre pass-6 resonant pump). */
    bool measurementLegacyFiltLegatoRetrig = false;
    /** Elite A/B: skip filter retrigger on release-tail same-note hits (pass #6 PR245 bug). */
    bool measurementLegacyPolyReleaseFiltBug = false;
};

class SynthEngine
{
public:
    static constexpr int kMaxVoices = 6;

    void prepare (double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;
    void panic() noexcept;

    void setParams (const RuntimeParams& p) noexcept;
    const RuntimeParams& getParams() const noexcept { return params_; }

    void render (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) noexcept;
    float readAndResetPeak() noexcept;
    std::uint8_t getActiveVoiceMask() const noexcept;

private:
    struct Voice
    {
        int note = -1;
        bool keyDown = false;
        float frequency = 440.0f;
        double phase = 0.0;
        double subPhase = 0.0;
        float detuneCents = 0.0f;
        float lastOscSample = 0.0f;
        float noiseLp = 0.0f;
        std::uint32_t voiceAge = 0;
        ExpAdsr ampEnv;
        ExpAdsr filtEnv;
        ZdfMoogLadder ladder1x;
        ZdfMoogLadder ladder2x;
        ZdfMoogLadder ladder4x;
        VoiceAnalogDrift analogDrift;
    };

    void updateEnvelopes() noexcept;
    void initParamSmoothers() noexcept;
    void applyVcfSmoothTime() noexcept;
    void handleMidi (const juce::MidiBuffer& midi) noexcept;
    int findFreeVoice() noexcept;
    int findVoiceForNote (int note) noexcept;
    void startVoice (Voice& v, int note, float velocity, bool retrigger) noexcept;
    void releaseVoice (Voice& v) noexcept;
    float cutoffHzForVoice (const Voice& v, float filtEnvLevel, float lfo, float smCutoff) const noexcept;
    float synthesizeOsc (const Voice& v, double phase, double subPhase, float blepInc, float subBlepInc, float pwm, double mipPhaseInc) const noexcept;
    float renderVoiceSample (Voice& v, float lfo, float smCutoff, float smRes, float smPwm) noexcept;
    float advanceLfo() noexcept;
    float polyBlep (float phase, float inc) const noexcept;
    float blepPulse (float phase, float inc, float pw) const noexcept;
    float lfoValueAtPhase (float phase) const noexcept;
    int maxPolyVoices() const noexcept;
    int filterOversampleFactor() const noexcept;
    void applyHpfCoefficients (float hz) noexcept;

    RuntimeParams params_{};
    OctaveMipSawBank mipOsc_;
    DiagTone diagTone_;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> masterGain_;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smFilterCutoff_;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smFilterRes_;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smPwm_;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smSubLvl_;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smNoise_;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smVcfDrive_;
    std::array<Voice, kMaxVoices> voices_{};
    juce::Random rng_;
    float lfoRandHold_ = 0.0f;
    double sampleRate_ = 48000.0;
    float peakHold_ = 0.0f;
    float lfoPhase_ = 0.0f;
    float lfoDelaySamples_ = 0.0f;
    float monoGlideFreq_ = 440.0f;
    int monoActiveNote_ = -1;
    std::uint32_t nextVoiceAge_ = 0;

    juce::dsp::IIR::Filter<float> hpfL_;
    juce::dsp::IIR::Filter<float> hpfR_;
    float hpfMix_ = 0.0f;
    float hpfMixTarget_ = 0.0f;
    float hpfMixSlew_ = 0.12f;
    float hpfCoefSlew_ = 0.08f;
    float hpfCoefHz_ = 220.0f;
    float hpfCoefHzTarget_ = 220.0f;
    int hpfActiveMode_ = 0;
    float hpfLastCoefHz_ = -1.0f;
    juce::dsp::ProcessSpec spec_{};

    BbdChorus chorus_;
};
} // namespace junovax::dsp