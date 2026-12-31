#include <cmath>
#include <iostream>
#include <juce_core/juce_core.h>
#include "Dsp/DrumPattern.h"
#include "Dsp/KickPitchMeasure.h"
#include "Dsp/MemphisPhonkEngine.h"
#include "Dsp/VoiceSpectralChecks.h"
#include "Dsp/PackExportOptions.h"

static int failures = 0;

#define EXPECT(cond, msg)                                                                          \
  do {                                                                                             \
    if (!(cond)) {                                                                                 \
      std::cerr << "FAIL: " << msg << '\n';                                                        \
      ++failures;                                                                                  \
    }                                                                                              \
  } while (0)

static float peak(const std::vector<float> &v) {
  float p = 0.0f;
  for (float s : v) {
    p = std::max(p, std::abs(s));
  }
  return p;
}

static float tailPeak(const std::vector<float> &v, int tailSamples = 128) {
  if (v.empty()) {
    return 0.0f;
  }
  const int start = std::max(0, static_cast<int>(v.size()) - tailSamples);
  float p = 0.0f;
  for (int i = start; i < static_cast<int>(v.size()); ++i) {
    p = std::max(p, std::abs(v[static_cast<size_t>(i)]));
  }
  return p;
}

static constexpr float kCeilingLin = 0.944060876285209f;

int main() {
  MemphisPhonkEngine engine(48000.0);
  const auto kick = engine.generateKick();
  const auto closedHat = engine.generateHihat(0.09f, false);
  EXPECT(!kick.empty(), "kick should have samples");
  EXPECT(peak(kick) > 0.05f, "kick should be audible");
  EXPECT(peak(kick) <= kCeilingLin + 1.0e-4f, "kick peak <= -0.5 dBFS export ceiling");
  EXPECT(tailPeak(kick) < 0.08f, "kick tail faded (no hard chop near -22 dBFS)");
  EXPECT(std::abs(kick.back()) < 0.01f, "kick last sample near zero after tail fade");

  EXPECT(!closedHat.empty(), "closed hat should have samples");
  EXPECT(peak(closedHat) <= kCeilingLin + 1.0e-4f, "closed hat peak <= -0.5 dBFS export ceiling");
  const float hatStep = VoiceSpectralChecks::maxSampleStepFirst(closedHat);
  EXPECT(hatStep < 0.58f, "closed hat transient max step (first 256) below 0.58 (pass #5 gate)");
  EXPECT(VoiceSpectralChecks::bandEnergyRelDb(closedHat, engine.getSampleRate(), 15000.0f,
                                               22000.0f) < -52.0f,
         "closed hat 15-22 kHz alias band below -52 dB rel (pass #5 gate)");

  const auto openHat = engine.generateHihat(0.32f, true);
  EXPECT(!openHat.empty(), "open hat should have samples");
  EXPECT(peak(openHat) <= kCeilingLin + 1.0e-4f, "open hat peak <= -0.5 dBFS export ceiling");
  const float openHatStep = VoiceSpectralChecks::maxSampleStepFirst(openHat);
  EXPECT(openHatStep < 0.54f, "open hat transient max step (first 256) below 0.54 (pass #6 gate)");
  EXPECT(VoiceSpectralChecks::bandEnergyRelDb(openHat, engine.getSampleRate(), 15000.0f,
                                               22000.0f) < -52.0f,
         "open hat 15-22 kHz alias band below -52 dB rel (pass #6 gate)");
  EXPECT(tailPeak(openHat) < 0.04f, "open hat tail faded below -28 dBFS (last 128 samples)");

  const auto snare = engine.generateSnare();
  EXPECT(!snare.empty(), "snare should have samples");
  EXPECT(peak(snare) <= kCeilingLin + 1.0e-4f, "snare peak <= -0.5 dBFS export ceiling");
  const float snareStep = VoiceSpectralChecks::maxSampleStepFirst(snare);
  EXPECT(snareStep < 0.66f, "snare transient max step (first 256) below 0.66");
  EXPECT(VoiceSpectralChecks::bandEnergyRelDb(snare, engine.getSampleRate(), 15000.0f, 22000.0f) <
             -48.0f,
         "snare 15-22 kHz alias band below -48 dB rel");

  const auto cowbell = engine.generateCowbell();
  EXPECT(!cowbell.empty(), "cowbell should have samples");
  EXPECT(peak(cowbell) <= kCeilingLin + 1.0e-4f, "cowbell peak <= -0.5 dBFS export ceiling");
  const float cowStep = VoiceSpectralChecks::maxSampleStepFirst(cowbell);
  EXPECT(cowStep < 0.52f, "cowbell transient max step (first 256) below 0.52 (pass #7 gate)");
  EXPECT(VoiceSpectralChecks::bandEnergyRelDb(cowbell, engine.getSampleRate(), 15000.0f, 22000.0f) <
             -58.0f,
         "cowbell 15-22 kHz alias band below -58 dB rel (pass #7 gate)");
  EXPECT(tailPeak(cowbell) < 0.035f, "cowbell tail faded below -29 dBFS (last 128 samples)");

  MemphisPhonkEngine engine44100(44100.0);
  engine44100.setSettings(MemphisPhonkEngine::settingsFromDust(0.35f, 7));
  const auto cow441 = engine44100.generateCowbell();
  EXPECT(tailPeak(cow441) < 0.035f, "cowbell tail at 44.1 kHz below -29 dBFS");
  EXPECT(VoiceSpectralChecks::maxSampleStepFirst(cow441) < 0.52f,
         "cowbell attack step at 44.1 kHz below 0.52");

  {
    const float defaultF0 = KickPitchMeasure::estimateFundamentalHz(kick, engine.getSampleRate());
    EXPECT(std::abs(defaultF0 - 44.0f) <= 0.5f,
           "default kick settled f0 within 0.5 Hz of 44 Hz end pitch");
    for (int i = 1; i <= 4; ++i) {
      const float kickStart = 125.0f + static_cast<float>(i) * 8.0f;
      const float kickEnd = 42.0f + static_cast<float>(i) * 2.0f;
      const auto variant = engine.generateKick(0.55f, kickStart, kickEnd, 18.0f);
      const float f0 = KickPitchMeasure::estimateFundamentalHz(variant, engine.getSampleRate());
      const float err = std::abs(f0 - kickEnd);
      EXPECT(err <= 0.5f, "export kick variant settled f0 within 0.5 Hz of endFreq");
    }
  }

  PackExportOptions opts;
  opts.primaryBpm = 118.0f;
  opts.bars = 2;
  opts.exportMidi = true;
  opts.exportStems = true;
  opts.writeMpcManifest = true;

  const auto loop = engine.generateDrumLoop(opts.primaryBpm, opts.bars, opts.swing, opts.pattern);
  EXPECT(loop.size() > 48000, "loop should be at least one second");
  EXPECT(peak(loop) <= kCeilingLin + 1.0e-4f, "drum loop peak <= -0.5 dBFS ceiling");

  const juce::File tmp = juce::File::getSpecialLocation(juce::File::tempDirectory)
                             .getChildFile("memphis_phonk_test");
  tmp.deleteRecursively();
  tmp.createDirectory();
  const juce::String result = engine.exportMpcKit(tmp, opts);
  EXPECT(result.contains("Exported"), result.toStdString());

  const juce::File kit = tmp.getChildFile("Memphis_Phonk_MPC_Kit");
  int wavCount = 0;
  for (auto &f : kit.findChildFiles(juce::File::findFiles, true, "*.wav")) {
    (void)f;
    ++wavCount;
  }
  EXPECT(wavCount >= 23, "expected at least 23 wav files with stems");

  EXPECT(kit.getChildFile("Memphis_Pattern.mid").existsAsFile(), "pattern midi");
  EXPECT(kit.getChildFile("PACK_MANIFEST.json").existsAsFile(), "manifest");

  PackExportOptions custom;
  custom.primaryBpm = 97.5f;
  custom.includeClassicTempos = false;
  custom.exportMidi = false;
  custom.exportStems = false;
  custom.writeMpcManifest = false;
  const juce::File tmpCustom = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                   .getChildFile("memphis_phonk_custom_bpm");
  tmpCustom.deleteRecursively();
  tmpCustom.createDirectory();
  EXPECT(engine.exportMpcKit(tmpCustom, custom).contains("Exported"), "custom bpm export");
  EXPECT(tmpCustom.getChildFile("Memphis_Phonk_MPC_Kit")
             .getChildFile("Memphis_Loop_98BPM.wav")
             .existsAsFile(),
         "loop at rounded BPM");

  DrumPattern sparse = DrumPattern::trapSparse();
  const auto sparseLoop = engine.generateDrumLoop(120.0f, 1, 0.0f, sparse);
  EXPECT(peak(sparseLoop) > 0.02f, "sparse pattern loop");

  opts.pattern = sparse;
  opts.batchBpmSweep = true;
  opts.includeClassicTempos = false;
  opts.exportStems = false;
  const juce::File batchTmp = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                  .getChildFile("memphis_phonk_batch_test");
  batchTmp.deleteRecursively();
  batchTmp.createDirectory();
  const juce::String batchMsg = engine.exportBatchKits(batchTmp, 2, opts);
  EXPECT(batchMsg.contains("Batch exported"), batchMsg.toStdString());

  if (failures == 0) {
    std::cout << "MemphisPhonkEngineTests: OK\n";
  }
  return failures == 0 ? 0 : 1;
}
