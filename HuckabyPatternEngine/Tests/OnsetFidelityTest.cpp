#include "DrumVoice.h"
#include "EliteMeasureCommon.h"

#include <JuceHeader.h>
#include <cmath>
#include <iostream>

namespace
{

struct OnsetCase final
{
    double hostHz;
    double fileHz;
    const char* goldenName;
};

constexpr OnsetCase kCases[] = {
    { 44100.0, 48000.0, "onset_pr235_host44100_file48000.wav" },
    { 48000.0, 48000.0, "onset_pr235_host48000_file48000.wav" },
    { 96000.0, 48000.0, "onset_pr235_host96000_file48000.wav" },
    { 44100.0, 96000.0, "onset_pr235_host44100_file96000.wav" },
    { 48000.0, 96000.0, "onset_pr235_host48000_file96000.wav" },
    { 96000.0, 96000.0, "onset_pr235_host96000_file96000.wav" },
};

juce::File goldenDir()
{
    return juce::File::getCurrentWorkingDirectory()
        .getChildFile("HuckabyPatternEngine/Tests/golden/onset");
}

int onsetSampleCount(double hostHz) noexcept
{
    return juce::jmax(8, static_cast<int>(std::llround(hostHz * 0.005)));
}

juce::AudioBuffer<float> renderVoiceOnset(double hostHz, double fileHz)
{
    auto sample = huckaby::measure::makeRepitchAliasProbe(fileHz, 7000.0f, 20500.0f, 0.9f);

    huckaby::DrumVoice voice;
    voice.setHostSampleRate(hostHz);
    voice.trigger(std::move(sample), 1.0f);

    const int n = onsetSampleCount(hostHz);
    juce::AudioBuffer<float> out(1, n);
    out.clear();
    voice.renderNextBlock(out, 0, n, hostHz);
    return out;
}

bool writeGoldens()
{
    const auto dir = goldenDir();
    dir.createDirectory();

    juce::WavAudioFormat format;
    for (const auto& c : kCases)
    {
        const auto out = renderVoiceOnset(c.hostHz, c.fileHz);
        const auto file = dir.getChildFile(c.goldenName);
        if (file.existsAsFile())
            file.deleteFile();

        std::unique_ptr<juce::FileOutputStream> stream(file.createOutputStream());
        if (stream == nullptr)
            return false;

        std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(
            stream.get(), static_cast<double>(c.hostHz), 1, 32, {}, 0));
        if (writer == nullptr)
            return false;

        stream.release();
        writer->writeFromFloatArrays(out.getArrayOfReadPointers(), 1, out.getNumSamples());
        std::cout << "wrote golden " << file.getFullPathName() << '\n';
    }

    return true;
}

float maxAbsError(const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    const int n = juce::jmin(a.getNumSamples(), b.getNumSamples());
    float worst = 0.0f;
    for (int i = 0; i < n; ++i)
        worst = juce::jmax(worst, std::abs(a.getSample(0, i) - b.getSample(0, i)));

    return worst;
}

bool loadMonoWav(const juce::File& file, juce::AudioBuffer<float>& out)
{
    juce::AudioFormatManager mgr;
    mgr.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(mgr.createReaderFor(file));
    if (reader == nullptr)
        return false;

    out.setSize(1, static_cast<int>(reader->lengthInSamples));
    reader->read(&out, 0, out.getNumSamples(), 0, true, true);
    return true;
}

} // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

    if (argc > 1 && juce::String(argv[1]) == "--write-goldens")
        return writeGoldens() ? 0 : 1;

    const auto dir = goldenDir();
    float worst = 0.0f;

    for (const auto& c : kCases)
    {
        const auto goldenFile = dir.getChildFile(c.goldenName);
        juce::AudioBuffer<float> expected;
        if (!loadMonoWav(goldenFile, expected))
        {
            std::cerr << "missing golden " << goldenFile.getFullPathName() << '\n';
            return 2;
        }

        const auto actual = renderVoiceOnset(c.hostHz, c.fileHz);
        const float err = maxAbsError(actual, expected);
        worst = juce::jmax(worst, err);
        std::cout << c.goldenName << " max_abs_error=" << err << '\n';
    }

    constexpr float kMaxAllowed = 1.0e-5f;
    if (worst > kMaxAllowed)
    {
        std::cerr << "onset fidelity FAIL worst=" << worst << " allowed=" << kMaxAllowed << '\n';
        return 3;
    }

    std::cout << "onset fidelity OK worst=" << worst << '\n';
    return 0;
}