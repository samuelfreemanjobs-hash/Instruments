#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

/** Realtime patch — macros and movement are resolved in buildPatch(). */
struct TrapPatch
{
    float attack = .01f, decay = .3f, sustain = .7f, release = .4f;
    float cutoff = 7000.f, gain = .2f, drive = 1.f, driveBase = 1.f, detune = 7.f;
    float resonance = 0.707f;
    float pitchEnvSemi = 0.f;
    float pitchEnvDecaySec = 0.045f;
    float pulseWidth = .5f;
    float portamentoSec = 0.f;
    float vibratoDepth = 0.f;
    float vibratoRate = 5.5f;
    float swellDepth = 0.f;
    float oscMorph = 0.5f;
    float noiseMix = 0.f;
    float ringModDepth = 0.f;
    float fmIndex = 1.f;
    float fmRatio = 2.f;
    float keyTrack = 1.f;
    int engine = 0;
    /** 0–2 SVF LP/HP/BP, 3 ladder LP, 4 comb, 5 formant. */
    int filterType = 0;
    int unisonVoices = 3;
};

struct TrapSample
{
    juce::AudioBuffer<float> audio;
    int root = 60, low = 0, high = 127, velLow = 0, velHigh = 127;
    double sourceRate = 44100.;
};
using TrapSamplePtr = std::shared_ptr<const TrapSample>;

class TrapSound final : public juce::SynthesiserSound
{
public:
    bool appliesToNote (int) override { return true; }
    bool appliesToChannel (int) override { return true; }
};

class TrapVoice final : public juce::SynthesiserVoice
{
public:
    void prepare (double sr);
    void reset();
    void setPatch (const TrapPatch& p);
    void setModWheel01 (float v) { modWheel01 = juce::jlimit (0.f, 1.f, v); }
    void setSamples (std::shared_ptr<const std::vector<TrapSamplePtr>> bank);
    bool canPlaySound (juce::SynthesiserSound* sound) override;
    void startNote (int note, float vel, juce::SynthesiserSound*, int wheel) override;
    void stopNote (float, bool allowTailOff) override;
    void pitchWheelMoved (int v) override;
    void controllerMoved (int cc, int value) override;
    void renderNextBlock (juce::AudioBuffer<float>& out, int start, int n) override;

private:
    float synthesizeEngine (int engine, double basePhase, double step, float morph, float pluckBrightBlend = 0.f);
    float applyFilter (float x, float cutoffHz, float res);
    void seedPhases();
    static float polyBlep (double phase, double dt);
    static float blepSaw (double phase, double dt);
    static float blepPulse (double phase, double dt, float width);
    static float blepTriangle (double phase, double dt);
    /** @param rateStep audio-rate phase increment per sample (for band-limit decision); defaults to @p dt */
    static float wavetableMorph (double phase, double dt, float morph, double rateStep = 0.);
    static double wrap (double p);
    static float triangle (float p);
    static float ladderStep (float in, float& z1, float& z2, float& z3, float& z4, float g);
    static float dcBlockSample (float x, float& zIn, float& zOut);
    float saturateDrive (float x);

    juce::ADSR env;
    juce::dsp::StateVariableTPTFilter<float> svf;
    int filterTypeApplied = 0;
    float ladderZ1 = 0.f, ladderZ2 = 0.f, ladderZ3 = 0.f, ladderZ4 = 0.f;
    float combBuf[4096]{};
    int combWrite = 0;
    std::array<juce::dsp::StateVariableTPTFilter<float>, 3> formants;
    TrapPatch patch;
    TrapSamplePtr activeSample;
    std::shared_ptr<const std::vector<TrapSamplePtr>> samples;
    double sampleRate = 44100., frequency = 440., targetFreq = 440., glideFreq = 440., bend = 1.;
    double phase = 0., phase2 = 0., phase3 = 0., phase4 = 0., subPhase = 0., modPhase = 0.;
    double carrierPhase = 0., syncPhase = 0.;
    double lfoPhase = 0.;
    double vibratoPhase = 0.;
    double noiseSeed = 12345.678;
    float velocity = 0.f, fastReleaseGain = 1.f, pitchEnv = 0.f, modWheel01 = 0.f;
    double pitchDecay = 0.;
    int midiNote = 60;
    float voiceDrift = 0.f;
    float dcBlockIn = 0.f;
    float dcBlockOut = 0.f;
    float driveOsPrev = 0.f;
    bool applyPostLfoHpf = false;
    int driveDeclickCounter = 0;
    int driveDeclickSamples = 1;
    int noiseOnsetCounter = 0;
    int noiseOnsetSamples = 1;
    int filterOnsetCounter = 0;
    int filterOnsetSamples = 1;
    int onsetBlendCounter = 0;
    int onsetBlendSamples = 1;
    int pluckBrightCounter = 0;
    int pluckBrightSamples = 1;
    float pluckOnsetAmt = 0.f;
    float morphAaLp = 0.f;
    float filterCutoffHeldHz = 7000.f;
    float logCutoffGlideStart = std::log (7000.f);
    float logCutoffGlideDest = std::log (7000.f);
    int cutoffGlideTotalSamples = 1;
    int cutoffGlideElapsedSamples = 0;
    float filterResHeld = 0.55f;
    float glideResonanceToward (float target) noexcept;
    float pitchTrackedCutoff (float baseHz) const;
    float pluckOnsetAmount() const noexcept;
    static constexpr double tau = juce::MathConstants<double>::twoPi;
};
