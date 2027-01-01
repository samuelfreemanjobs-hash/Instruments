// Offline metrics for CHORD ENGINE preview synth (elite sound-quality pass).
#include "../../Products/ChordEngine/Source/PreviewSynth.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace
{
double gSampleRate = 48000.0;
constexpr int kBlockSize = 512;

void setSampleRate(double hz)
{
    gSampleRate = hz > 0.0 ? hz : 48000.0;
}

float measurePeakDbfs(const std::vector<float>& mono)
{
    float peak = 0.0f;
    for (float s : mono)
        peak = std::max(peak, std::abs(s));
    if (peak <= 1.0e-12f)
        return -120.0f;
    return 20.0f * static_cast<float>(std::log10(static_cast<double>(peak)));
}

void renderNoteWithNoteOff(disklordz::chordengine::PreviewSynth& synth,
                           int midiNote,
                           float velocity,
                           double holdSeconds,
                           double tailSeconds,
                           std::vector<float>& out,
                           int& noteOffIndex)
{
    out.clear();
    noteOffIndex = 0;
    synth.reset();
    synth.noteOn(midiNote, velocity);

    const int holdSamples = static_cast<int>(holdSeconds * gSampleRate);
    const int tailSamples = static_cast<int>(tailSeconds * gSampleRate);
    const int totalSamples = holdSamples + tailSamples;
    juce::AudioBuffer<float> block(2, kBlockSize);
    int written = 0;
    while (written < totalSamples)
    {
        const int n = std::min(kBlockSize, totalSamples - written);
        block.setSize(2, n, false, false, true);

        if (written < holdSamples && written + n > holdSamples)
        {
            const int pre = holdSamples - written;
            if (pre > 0)
            {
                block.setSize(2, pre, false, false, true);
                synth.render(block);
                for (int i = 0; i < pre; ++i)
                    out.push_back(block.getSample(0, i));
                written += pre;
            }
            noteOffIndex = static_cast<int>(out.size());
            synth.noteOff(midiNote);
            const int post = n - pre;
            if (post > 0)
            {
                block.setSize(2, post, false, false, true);
                synth.render(block);
                for (int i = 0; i < post; ++i)
                    out.push_back(block.getSample(0, i));
                written += post;
            }
            continue;
        }

        synth.render(block);
        for (int i = 0; i < n; ++i)
            out.push_back(block.getSample(0, i));
        written += n;
    }
}

void renderNote(disklordz::chordengine::PreviewSynth& synth,
                int midiNote,
                float velocity,
                double seconds,
                std::vector<float>& out)
{
    out.clear();
    const int totalSamples = static_cast<int>(seconds * gSampleRate);
    out.reserve(static_cast<size_t>(totalSamples));

    juce::AudioBuffer<float> block(2, kBlockSize);
    synth.reset();
    synth.noteOn(midiNote, velocity);

    int written = 0;
    while (written < totalSamples)
    {
        const int n = std::min(kBlockSize, totalSamples - written);
        block.setSize(2, n, false, false, true);
        synth.render(block);
        for (int i = 0; i < n; ++i)
            out.push_back(block.getSample(0, i));
        written += n;
    }
}

void renderChord(disklordz::chordengine::PreviewSynth& synth,
                 const int* notes,
                 int numNotes,
                 float velocity,
                 double seconds,
                 std::vector<float>& out)
{
    out.clear();
    synth.reset();
    for (int i = 0; i < numNotes; ++i)
        synth.noteOn(notes[i], velocity);

    const int totalSamples = static_cast<int>(seconds * gSampleRate);
    juce::AudioBuffer<float> block(2, kBlockSize);
    int written = 0;
    while (written < totalSamples)
    {
        const int n = std::min(kBlockSize, totalSamples - written);
        block.setSize(2, n, false, false, true);
        synth.render(block);
        for (int i = 0; i < n; ++i)
            out.push_back(block.getSample(0, i));
        written += n;
    }
}

/** Log10 ratio of HF (>4 kHz) to full-band RMS (negative = darker / less HF). */
double measureHfExcessDb(const std::vector<float>& mono, double sampleRate, double hfStartHz = 4000.0)
{
    const int n = static_cast<int>(mono.size());
    if (n < 4096)
        return 0.0;

    constexpr int fftOrder = 14;
    constexpr int fftSize = 1 << fftOrder;
    juce::dsp::FFT fft(fftOrder);

    std::vector<float> windowed(static_cast<size_t>(fftSize * 2), 0.0f);
    const int start = std::max(0, n - fftSize);
    for (int i = 0; i < fftSize; ++i)
    {
        const float w = 0.5f
                        * (1.0f
                           - std::cos(juce::MathConstants<float>::twoPi * static_cast<float>(i)
                                      / static_cast<float>(fftSize - 1)));
        windowed[static_cast<size_t>(i)] = mono[static_cast<size_t>(start + i)] * w;
    }

    fft.performRealOnlyForwardTransform(windowed.data());

    const double binHz = sampleRate / static_cast<double>(fftSize);
    const int hfBin = static_cast<int>(hfStartHz / binHz);

    double powTotal = 0.0;
    double powHf = 0.0;
    for (int bin = 1; bin < fftSize / 2; ++bin)
    {
        const float re = windowed[static_cast<size_t>(bin * 2)];
        const float im = windowed[static_cast<size_t>(bin * 2 + 1)];
        const double p = static_cast<double>(re * re + im * im);
        powTotal += p;
        if (bin >= hfBin)
            powHf += p;
    }

    if (powTotal <= 1.0e-24 || powHf <= 1.0e-24)
        return -120.0;
    return 10.0 * std::log10(powHf / powTotal);
}

/** Strongest FFT bin above ~4 kHz excluding narrow guards around expected harmonics. */
double measureAliasPeakDbfs(const std::vector<float>& mono, double sampleRate, float fundamentalHz)
{
    const int n = static_cast<int>(mono.size());
    if (n < 4096)
        return -120.0;

    constexpr int fftOrder = 14;
    constexpr int fftSize = 1 << fftOrder;
    juce::dsp::FFT fft(fftOrder);

    std::vector<float> windowed(static_cast<size_t>(fftSize * 2), 0.0f);
    const int start = std::max(0, n - fftSize);
    for (int i = 0; i < fftSize; ++i)
    {
        const float w = 0.5f
                        * (1.0f
                           - std::cos(juce::MathConstants<float>::twoPi * static_cast<float>(i)
                                      / static_cast<float>(fftSize - 1)));
        windowed[static_cast<size_t>(i)] = mono[static_cast<size_t>(start + i)] * w;
    }

    fft.performRealOnlyForwardTransform(windowed.data());

    const double binHz = sampleRate / static_cast<double>(fftSize);
    constexpr double aliasFloorHz = 4000.0;
    const double guardHz = std::max(40.0, static_cast<double>(fundamentalHz) * 0.04);

    float peakMag = 0.0f;
    for (int bin = static_cast<int>(aliasFloorHz / binHz); bin < fftSize / 2; ++bin)
    {
        const double freq = bin * binHz;
        bool nearHarmonic = false;
        for (int h = 1; h <= 24; ++h)
        {
            const double expected = static_cast<double>(fundamentalHz) * static_cast<double>(h);
            if (std::abs(freq - expected) < guardHz)
            {
                nearHarmonic = true;
                break;
            }
        }
        if (nearHarmonic)
            continue;

        const float re = windowed[static_cast<size_t>(bin * 2)];
        const float im = windowed[static_cast<size_t>(bin * 2 + 1)];
        const float mag = std::sqrt(re * re + im * im);
        peakMag = std::max(peakMag, mag);
    }

    if (peakMag <= 1.0e-12f)
        return -120.0;
    return 20.0 * std::log10(static_cast<double>(peakMag) / static_cast<double>(fftSize));
}

float measureMaxStepDbfs(const std::vector<float>& mono, int start, int length)
{
    float peak = 0.0f;
    const int end = std::min(static_cast<int>(mono.size()) - 1, start + length);
    for (int i = std::max(1, start + 1); i <= end; ++i)
        peak = std::max(peak, std::abs(mono[static_cast<size_t>(i)] - mono[static_cast<size_t>(i - 1)]));
    if (peak <= 1.0e-12f)
        return -120.0f;
    return 20.0f * static_cast<float>(std::log10(static_cast<double>(peak)));
}

float highPassClickEstimate(const std::vector<float>& mono, int start, int length)
{
    float z = 0.0f;
    float prevIn = 0.0f;
    float peak = 0.0f;
    const int end = std::min(static_cast<int>(mono.size()), start + length);
    for (int i = start; i < end; ++i)
    {
        const float x = mono[static_cast<size_t>(i)];
        const float hp = x - prevIn + 0.995f * z;
        z = hp;
        prevIn = x;
        peak = std::max(peak, std::abs(hp));
    }
    return peak;
}

float measureNoteOnClickPeakDbfs(disklordz::chordengine::PreviewSynth& synth, int midiNote)
{
    std::vector<float> mono;
    renderNote(synth, midiNote, 0.9f, 0.05, mono);
    const int clickWindow =
        std::min(static_cast<int>(mono.size()), static_cast<int>(0.003 * gSampleRate));
    float peak = highPassClickEstimate(mono, 0, clickWindow);
    if (peak <= 1.0e-12f)
        return -120.0f;
    return 20.0f * static_cast<float>(std::log10(static_cast<double>(peak)));
}

float measureOnsetTransientExcessDbfs(const std::vector<float>& mono, int onset, int window)
{
    const int postEnd = std::min(static_cast<int>(mono.size()), onset + window);
    const int postStart = onset;
    const int preEnd = onset;
    const int preStart = std::max(0, onset - window);
    if (postEnd <= postStart || preEnd <= preStart)
        return -120.0f;

    float stepPost = 0.0f;
    for (int i = postStart + 1; i < postEnd; ++i)
        stepPost =
            std::max(stepPost, std::abs(mono[static_cast<size_t>(i)] - mono[static_cast<size_t>(i - 1)]));

    float stepPre = 0.0f;
    for (int i = preStart + 1; i < preEnd; ++i)
        stepPre =
            std::max(stepPre, std::abs(mono[static_cast<size_t>(i)] - mono[static_cast<size_t>(i - 1)]));

    const float excess = std::max(0.0f, stepPost - stepPre);
    if (excess <= 1.0e-12f)
        return -120.0f;
    return 20.0f * static_cast<float>(std::log10(static_cast<double>(excess)));
}

/** Max |Δsample| from 3.5–7 ms — bright attack mix morph into dark sustain. */
double measureAttackMixTransitionStepDbfs(const std::vector<float>& mono, double sampleRate)
{
    const int start = std::max(1, static_cast<int>(3.5e-3 * sampleRate));
    const int end = std::min(static_cast<int>(mono.size()) - 1, static_cast<int>(7.0e-3 * sampleRate));
    float peak = 0.0f;
    for (int i = start + 1; i <= end; ++i)
        peak = std::max(
            peak,
            std::abs(mono[static_cast<size_t>(i)] - mono[static_cast<size_t>(i - 1)]));

    if (peak <= 1.0e-12f)
        return -120.0;
    return 20.0 * std::log10(static_cast<double>(peak));
}

double measureSustainRmsDbfs(const std::vector<float>& mono,
                               double sampleRate,
                               double tStartSec,
                               double tEndSec)
{
    const int i0 = static_cast<int>(tStartSec * sampleRate);
    const int i1 = std::min(static_cast<int>(mono.size()), static_cast<int>(tEndSec * sampleRate));
    if (i1 <= i0)
        return -120.0;

    double sum = 0.0;
    for (int i = i0; i < i1; ++i)
    {
        const double s = mono[static_cast<size_t>(i)];
        sum += s * s;
    }
    const double rms = std::sqrt(sum / static_cast<double>(i1 - i0));
    if (rms <= 1.0e-12)
        return -120.0;
    return 20.0 * std::log10(rms);
}

/** Hard swap (pass #3 sequencer): note-off entire chord then attack next. */
float measureChordStepSwitchClickHardSwap(disklordz::chordengine::PreviewSynth& synth)
{
    constexpr int chordA[] = { 45, 48, 51, 57 };
    constexpr int chordB[] = { 45, 48, 53, 58 };
    constexpr float velocity = 0.9f;

    std::vector<float> mono;
    mono.clear();
    synth.reset();
    for (int n : chordA)
        synth.noteOn(n, velocity);

    const int holdSamples = static_cast<int>(1.5 * gSampleRate);
    const int switchAt = holdSamples;
    juce::AudioBuffer<float> block(2, kBlockSize);
    int written = 0;
    while (written < holdSamples + static_cast<int>(0.02 * gSampleRate))
    {
        const int n = std::min(kBlockSize, holdSamples + static_cast<int>(0.02 * gSampleRate) - written);
        block.setSize(2, n, false, false, true);

        if (written <= switchAt && written + n > switchAt)
        {
            const int pre = switchAt - written;
            if (pre > 0)
            {
                block.setSize(2, pre, false, false, true);
                synth.render(block);
                for (int i = 0; i < pre; ++i)
                    mono.push_back(block.getSample(0, i));
                written += pre;
            }
            for (int note : chordA)
                synth.noteOff(note);
            for (int note : chordB)
                synth.noteOn(note, velocity, false);
            const int post = n - pre;
            if (post > 0)
            {
                block.setSize(2, post, false, false, true);
                synth.render(block);
                for (int i = 0; i < post; ++i)
                    mono.push_back(block.getSample(0, i));
                written += post;
            }
            continue;
        }

        synth.render(block);
        for (int i = 0; i < n; ++i)
            mono.push_back(block.getSample(0, i));
        written += n;
    }

    const int clickWindow = static_cast<int>(0.006 * gSampleRate);
    const float peak = highPassClickEstimate(mono, switchAt, clickWindow);
    if (peak <= 1.0e-12f)
        return -120.0f;
    return 20.0f * static_cast<float>(std::log10(static_cast<double>(peak)));
}

#if defined(CHORDENGINE_PREVIEW_RETARGET)
/** Legato retarget (pass #4): sustain shared tones, release/add only diffs. */
float measureChordStepSwitchClickLegato(disklordz::chordengine::PreviewSynth& synth)
{
    constexpr int chordA[] = { 45, 48, 51, 57 };
    constexpr int chordB[] = { 45, 48, 53, 58 };
    constexpr float velocity = 0.9f;

    std::vector<float> mono;
    synth.reset();
    for (int n : chordA)
        synth.noteOn(n, velocity);

    const int switchAt = static_cast<int>(1.5 * gSampleRate);
    juce::AudioBuffer<float> block(2, kBlockSize);
    int written = 0;
    while (written < switchAt + static_cast<int>(0.02 * gSampleRate))
    {
        const int n = std::min(kBlockSize,
                               switchAt + static_cast<int>(0.02 * gSampleRate) - written);
        block.setSize(2, n, false, false, true);

        if (written <= switchAt && written + n > switchAt)
        {
            const int pre = switchAt - written;
            if (pre > 0)
            {
                block.setSize(2, pre, false, false, true);
                synth.render(block);
                for (int i = 0; i < pre; ++i)
                    mono.push_back(block.getSample(0, i));
                written += pre;
            }
            synth.retargetNotes(chordB, 4, velocity);
            const int post = n - pre;
            if (post > 0)
            {
                block.setSize(2, post, false, false, true);
                synth.render(block);
                for (int i = 0; i < post; ++i)
                    mono.push_back(block.getSample(0, i));
                written += post;
            }
            continue;
        }

        synth.render(block);
        for (int i = 0; i < n; ++i)
            mono.push_back(block.getSample(0, i));
        written += n;
    }

    const int clickWindow = static_cast<int>(0.006 * gSampleRate);
    const float peak = highPassClickEstimate(mono, switchAt, clickWindow);
    if (peak <= 1.0e-12f)
        return -120.0f;
    return 20.0f * static_cast<float>(std::log10(static_cast<double>(peak)));
}
#endif

double benchmarkCpuPercentFullChord()
{
    disklordz::chordengine::PreviewSynth synth;
    synth.prepare(gSampleRate);

    constexpr int chordNotes[] = { 52, 55, 58, 62, 65, 69, 72, 76 };
    for (int note : chordNotes)
        synth.noteOn(note, 0.85f);

    juce::AudioBuffer<float> block(2, kBlockSize);
    const int blocks = static_cast<int>((2.0 * gSampleRate) / static_cast<double>(kBlockSize));

    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b)
        synth.render(block);
    const auto t1 = std::chrono::steady_clock::now();

    const double wallSec = std::chrono::duration<double>(t1 - t0).count();
    const double audioSec = static_cast<double>(blocks * kBlockSize) / gSampleRate;
    return 100.0 * (wallSec / audioSec);
}

struct Metrics
{
    double alias_peak_dbfs_midi84 = -120.0;
    double alias_peak_dbfs_midi72 = -120.0;
    double note_on_click_dbfs_midi60 = -120.0;
    double note_off_click_dbfs_midi60 = -120.0;
    double note_off_transient_excess_dbfs_midi60 = -120.0;
    double note_on_transient_excess_dbfs_midi60 = -120.0;
    double output_peak_dbfs_1voice = -120.0;
    double output_peak_dbfs_chord = -120.0;
    double output_peak_dbfs_8voice = -120.0;
    double hf_energy_ratio_db_trap_chord = -120.0;
    double hf_energy_ratio_db_midi84 = -120.0;
    double chord_step_switch_click_dbfs = -120.0;
    double chord_step_switch_click_dbfs_hard = -120.0;
    double attack_mix_transition_step_dbfs = -120.0;
    double sustain_rms_dbfs_midi60 = -120.0;
    double cpu_percent_8_voice = 0.0;
};

Metrics captureAll()
{
    Metrics m;
    disklordz::chordengine::PreviewSynth synth;
    synth.prepare(gSampleRate);
    std::vector<float> mono;

    renderNote(synth, 84, 0.9f, 1.5, mono);
    m.hf_energy_ratio_db_midi84 = measureHfExcessDb(mono, gSampleRate);
    m.alias_peak_dbfs_midi84 =
        measureAliasPeakDbfs(mono, gSampleRate, juce::MidiMessage::getMidiNoteInHertz(84));

    synth.reset();
    renderNote(synth, 72, 0.9f, 1.5, mono);
    m.alias_peak_dbfs_midi72 =
        measureAliasPeakDbfs(mono, gSampleRate, juce::MidiMessage::getMidiNoteInHertz(72));

    synth.reset();
    m.note_on_click_dbfs_midi60 = measureNoteOnClickPeakDbfs(synth, 60);
    synth.reset();
    mono.clear();
    renderNote(synth, 60, 0.9f, 0.5, mono);
    m.attack_mix_transition_step_dbfs =
        measureAttackMixTransitionStepDbfs(mono, gSampleRate);
    m.sustain_rms_dbfs_midi60 =
        measureSustainRmsDbfs(mono, gSampleRate, 0.25, 0.45);

    synth.reset();
    mono.clear();
    renderNote(synth, 60, 0.9f, 0.08, mono);
    m.note_on_transient_excess_dbfs_midi60 =
        measureOnsetTransientExcessDbfs(mono, 0, static_cast<int>(0.004 * gSampleRate));

    synth.reset();
    mono.clear();
    int noteOffIndex = 0;
    renderNoteWithNoteOff(synth, 60, 0.9f, 0.35, 0.2, mono, noteOffIndex);
    const int offWindow = static_cast<int>(0.008 * gSampleRate);
    const float offClick = highPassClickEstimate(mono, noteOffIndex, offWindow);
    m.note_off_click_dbfs_midi60 =
        offClick > 1.0e-12f
            ? 20.0f * static_cast<float>(std::log10(static_cast<double>(offClick)))
            : -120.0f;
    const int preWindow = static_cast<int>(0.008 * gSampleRate);
    const float stepBefore =
        measureMaxStepDbfs(mono, noteOffIndex - preWindow, preWindow);
    const float stepAfter =
        measureMaxStepDbfs(mono, noteOffIndex, offWindow);
    const float stepExcess = std::max(0.0f, stepAfter - stepBefore);
    m.note_off_transient_excess_dbfs_midi60 =
        stepExcess > 1.0e-12f
            ? 20.0f * static_cast<float>(std::log10(static_cast<double>(stepExcess)))
            : -120.0f;

    constexpr double kPeakRenderSec = 0.8;
    synth.reset();
    constexpr int single[] = { 60 };
    renderChord(synth, single, 1, 0.9f, kPeakRenderSec, mono);
    m.output_peak_dbfs_1voice = measurePeakDbfs(mono);

    synth.reset();
    constexpr int chord[] = { 48, 52, 55, 60 };
    renderChord(synth, chord, 4, 0.9f, kPeakRenderSec, mono);
    m.output_peak_dbfs_chord = measurePeakDbfs(mono);

    synth.reset();
    constexpr int denseChord[] = { 52, 55, 58, 62, 65, 69, 72, 76 };
    renderChord(synth, denseChord, 8, 0.9f, kPeakRenderSec, mono);
    m.output_peak_dbfs_8voice = measurePeakDbfs(mono);

    synth.reset();
    constexpr int trapChord[] = { 45, 48, 51, 57 };
    renderChord(synth, trapChord, 4, 0.9f, 6.0, mono);
    m.hf_energy_ratio_db_trap_chord = measureHfExcessDb(mono, gSampleRate);

    synth.reset();
    m.chord_step_switch_click_dbfs_hard = measureChordStepSwitchClickHardSwap(synth);
    synth.reset();
#if defined(CHORDENGINE_PREVIEW_RETARGET)
    m.chord_step_switch_click_dbfs = measureChordStepSwitchClickLegato(synth);
#else
    m.chord_step_switch_click_dbfs = m.chord_step_switch_click_dbfs_hard;
#endif // CHORDENGINE_PREVIEW_RETARGET

    m.cpu_percent_8_voice = benchmarkCpuPercentFullChord();
    return m;
}

} // namespace

bool writeMonoWav(const juce::File& file, const std::vector<float>& mono, double sampleRate)
{
    juce::AudioBuffer<float> buf(1, static_cast<int>(mono.size()));
    for (size_t i = 0; i < mono.size(); ++i)
        buf.setSample(0, static_cast<int>(i), mono[static_cast<size_t>(i)]);

    file.getParentDirectory().createDirectory();
    file.deleteFile();

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::FileOutputStream> stream(file.createOutputStream());
    if (stream == nullptr)
        return false;

    std::unique_ptr<juce::AudioFormatWriter> writer(
        wav.createWriterFor(stream.release(), sampleRate, 1u, 16, {}, 0));
    if (writer == nullptr)
        return false;
    return writer->writeFromAudioSampleBuffer(buf, 0, buf.getNumSamples());
}

void attenuateToCeilingOnly(std::vector<float>& mono, float ceilingDbfs)
{
    const float peak = std::pow(10.0f, measurePeakDbfs(mono) / 20.0f);
    const float target = std::pow(10.0f, ceilingDbfs / 20.0f);
    if (peak > target && peak > 1.0e-12f)
    {
        const float g = target / peak;
        for (float& s : mono)
            s *= g;
    }
}

void exportRawPeakWavs()
{
    disklordz::chordengine::PreviewSynth synth;
    synth.prepare(gSampleRate);
    std::vector<float> mono;
    constexpr double seconds = 0.8;
    constexpr float velocity = 0.9f;

    constexpr int single[] = { 60 };
    renderChord(synth, single, 1, velocity, seconds, mono);
    writeMonoWav(juce::File::getCurrentWorkingDirectory().getChildFile("raw_1voice.wav"), mono,
                 gSampleRate);

    synth.reset();
    constexpr int chord4[] = { 48, 52, 55, 60 };
    renderChord(synth, chord4, 4, velocity, seconds, mono);
    writeMonoWav(juce::File::getCurrentWorkingDirectory().getChildFile("raw_4voice.wav"), mono,
                 gSampleRate);

    synth.reset();
    constexpr int chord8[] = { 52, 55, 58, 62, 65, 69, 72, 76 };
    renderChord(synth, chord8, 8, velocity, seconds, mono);
    writeMonoWav(juce::File::getCurrentWorkingDirectory().getChildFile("raw_8voice.wav"), mono,
                 gSampleRate);
}

void exportDemoWavs()
{
    disklordz::chordengine::PreviewSynth synth;
    synth.prepare(gSampleRate);
    std::vector<float> mono;

    renderNote(synth, 84, 0.9f, 3.0, mono);
    attenuateToCeilingOnly(mono, -0.5f);
    writeMonoWav(juce::File::getCurrentWorkingDirectory().getChildFile("demo_single_c6.wav"), mono,
                 gSampleRate);

    synth.reset();
    renderNote(synth, 60, 0.9f, 3.0, mono);
    attenuateToCeilingOnly(mono, -0.5f);
    writeMonoWav(juce::File::getCurrentWorkingDirectory().getChildFile("demo_single_a3.wav"), mono,
                 gSampleRate);

    synth.reset();
    constexpr int trapChord[] = { 45, 48, 51, 57 };
    renderChord(synth, trapChord, 4, 0.9f, 6.0, mono);
    attenuateToCeilingOnly(mono, -0.5f);
    writeMonoWav(juce::File::getCurrentWorkingDirectory().getChildFile("demo_trap_chord.wav"), mono,
                 gSampleRate);

    synth.reset();
    constexpr int denseChord[] = { 52, 55, 58, 62, 65, 69, 72, 76 };
    renderChord(synth, denseChord, 8, 0.9f, 4.0, mono);
    attenuateToCeilingOnly(mono, -0.5f);
    writeMonoWav(juce::File::getCurrentWorkingDirectory().getChildFile("demo_dense_8voice.wav"),
                 mono, gSampleRate);
}

void printMetrics(const Metrics& m)
{
    std::printf("sample_rate=%.0f buffer=%d\n", gSampleRate, kBlockSize);
    std::printf("alias_peak_dbfs_midi84=%.3f\n", m.alias_peak_dbfs_midi84);
    std::printf("alias_peak_dbfs_midi72=%.3f\n", m.alias_peak_dbfs_midi72);
    std::printf("note_on_click_dbfs_midi60=%.3f\n", m.note_on_click_dbfs_midi60);
    std::printf("note_off_click_dbfs_midi60=%.3f\n", m.note_off_click_dbfs_midi60);
    std::printf("note_on_transient_excess_dbfs_midi60=%.3f\n", m.note_on_transient_excess_dbfs_midi60);
    std::printf("note_off_transient_excess_dbfs_midi60=%.3f\n",
                m.note_off_transient_excess_dbfs_midi60);
    std::printf("attack_mix_transition_step_dbfs=%.3f\n", m.attack_mix_transition_step_dbfs);
    std::printf("sustain_rms_dbfs_midi60=%.3f\n", m.sustain_rms_dbfs_midi60);
    std::printf("output_peak_dbfs_1voice=%.3f\n", m.output_peak_dbfs_1voice);
    std::printf("output_peak_dbfs_chord=%.3f\n", m.output_peak_dbfs_chord);
    std::printf("output_peak_dbfs_8voice=%.3f\n", m.output_peak_dbfs_8voice);
    std::printf("hf_energy_ratio_db_trap_chord=%.3f\n", m.hf_energy_ratio_db_trap_chord);
    std::printf("hf_energy_ratio_db_midi84=%.3f\n", m.hf_energy_ratio_db_midi84);
    std::printf("chord_step_switch_click_dbfs=%.3f\n", m.chord_step_switch_click_dbfs);
    std::printf("chord_step_switch_click_dbfs_hard=%.3f\n", m.chord_step_switch_click_dbfs_hard);
    std::printf("cpu_percent_8_voice=%.4f\n", m.cpu_percent_8_voice);
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr,
                     "Usage: %s all [sampleRate]|all-multi|export-wavs|export-raw\n",
                     argv[0]);
        return 1;
    }

    if (std::strcmp(argv[1], "export-raw") == 0)
    {
        if (argc >= 3)
            setSampleRate(std::atof(argv[2]));
        exportRawPeakWavs();
        std::printf("wrote raw_1voice.wav raw_4voice.wav raw_8voice.wav\n");
        return 0;
    }

    if (std::strcmp(argv[1], "export-wavs") == 0)
    {
        if (argc >= 3)
            setSampleRate(std::atof(argv[2]));
        exportDemoWavs();
        std::printf("wrote demo_single_c6.wav demo_single_a3.wav demo_trap_chord.wav demo_dense_8voice.wav\n");
        return 0;
    }

    if (std::strcmp(argv[1], "all-multi") == 0)
    {
        const double rates[] = { 44100.0, 48000.0, 96000.0 };
        for (double rate : rates)
        {
            setSampleRate(rate);
            printMetrics(captureAll());
            std::printf("---\n");
        }
        return 0;
    }

    if (std::strcmp(argv[1], "all") == 0)
    {
        if (argc >= 3)
            setSampleRate(std::atof(argv[2]));
        printMetrics(captureAll());
        return 0;
    }

    return 1;
}