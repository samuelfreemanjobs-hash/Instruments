// AUTO-GENERATED — do not edit. Run scripts/vst/daily_preset_batch.py

#include "Presets/ActiveAgentSeeds.h"
#include "Engine/SynthParams.h"

#include <vector>

namespace pluggva::presets
{

namespace
{
SynthParams base() { return SynthParams {}; }
} // namespace

std::vector<FactoryPreset> getActiveAgentSeeds()
{
    return {
        { "Southside Sub (1124)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.4993f;
              p.ampSustain = 0.8716f;
              p.drive = 0.4025f;
              p.filterCutoff = 0.3195f;
              p.glideMs = 119.9840f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.9296f;
              return p;
          }() },
        { "Memphis Undertow (1124)", "TRAP", [] {
              auto p = base();
              p.drive = 0.3537f;
              p.filterCutoff = 0.3689f;
              p.osc1Wave = Waveform::saw;
              p.osc2DetuneCents = -15.9929f;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.6888f;
              p.unisonAmount = 0.8779f;
              p.unisonSpreadCents = 27.8007f;
              return p;
          }() },
        { "Carti Bell Pluck (1124)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0790f;
              p.ampRelease = 0.3066f;
              p.ampSustain = 0.0000f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8266f;
              p.glideMs = 32.0228f;
              p.osc2DetuneCents = 10.0228f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Nardo Bell Pluck (1124)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0797f;
              p.ampRelease = 0.3060f;
              p.ampSustain = 0.0000f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8260f;
              p.glideMs = 32.0384f;
              p.osc2DetuneCents = 10.0384f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Brick Wall (1124)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.4800f;
              p.drive = 0.2866f;
              p.filterCutoff = 0.5381f;
              p.glideMs = 75.0644f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.unisonAmount = 0.9148f;
              p.unisonSpreadCents = 29.7857f;
              return p;
          }() },
        { "Travis Hook (1124)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.5200f;
              p.drift = 0.2000f;
              p.filterCutoff = 0.7081f;
              p.glideMs = 115.0654f;
              p.stereoWidth = 0.4200f;
              p.unisonAmount = 0.5448f;
              return p;
          }() },
        { "Trap Knife (1124)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.1436f;
              p.ampSustain = 0.0304f;
              p.crush = 0.1440f;
              p.drive = 0.5274f;
              p.filtEnvAmt = 0.8644f;
              p.filterRes = 0.4859f;
              return p;
          }() },
        { "Whole Drift (1124)", "TRAP", [] {
              auto p = base();
              p.ampSustain = 0.6105f;
              p.chorus = 0.3600f;
              p.filterCutoff = 0.5881f;
              p.glideMs = 145.1140f;
              p.unisonAmount = 0.4723f;
              return p;
          }() },
        { "Southside Sub (1125)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.4916f;
              p.ampSustain = 0.8820f;
              p.drive = 0.4025f;
              p.filterCutoff = 0.3194f;
              p.glideMs = 119.8101f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.9225f;
              return p;
          }() },
        { "Memphis Undertow (1125)", "TRAP", [] {
              auto p = base();
              p.drive = 0.3537f;
              p.filterCutoff = 0.3701f;
              p.osc1Wave = Waveform::saw;
              p.osc2DetuneCents = -16.1778f;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.6837f;
              p.unisonAmount = 0.8779f;
              p.unisonSpreadCents = 28.0071f;
              return p;
          }() },
        { "Carti Bell Pluck (1125)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0689f;
              p.ampRelease = 0.3094f;
              p.ampSustain = 0.0036f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8210f;
              p.glideMs = 31.8316f;
              p.osc2DetuneCents = 9.8316f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Nardo Bell Pluck (1125)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0687f;
              p.ampRelease = 0.3095f;
              p.ampSustain = 0.0043f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8217f;
              p.glideMs = 31.8419f;
              p.osc2DetuneCents = 9.8419f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Brick Wall (1125)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.4800f;
              p.drive = 0.2866f;
              p.filterCutoff = 0.5423f;
              p.glideMs = 74.8613f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.unisonAmount = 0.9148f;
              p.unisonSpreadCents = 30.0644f;
              return p;
          }() },
        { "Travis Hook (1125)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.5200f;
              p.drift = 0.2000f;
              p.filterCutoff = 0.7123f;
              p.glideMs = 114.8621f;
              p.stereoWidth = 0.4200f;
              p.unisonAmount = 0.5448f;
              return p;
          }() },
        { "Trap Knife (1125)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.1304f;
              p.ampSustain = 0.0459f;
              p.crush = 0.1545f;
              p.drive = 0.5274f;
              p.filtEnvAmt = 0.8636f;
              p.filterRes = 0.4752f;
              return p;
          }() },
        { "Whole Drift (1125)", "TRAP", [] {
              auto p = base();
              p.ampSustain = 0.6271f;
              p.chorus = 0.3600f;
              p.filterCutoff = 0.5948f;
              p.glideMs = 144.9072f;
              p.unisonAmount = 0.4723f;
              return p;
          }() },
        { "Southside Sub (1126)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.5090f;
              p.ampSustain = 0.8890f;
              p.drive = 0.4096f;
              p.filterCutoff = 0.3195f;
              p.glideMs = 119.9840f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.9094f;
              return p;
          }() },
        { "Memphis Undertow (1126)", "TRAP", [] {
              auto p = base();
              p.drive = 0.3588f;
              p.filterCutoff = 0.3689f;
              p.osc1Wave = Waveform::saw;
              p.osc2DetuneCents = -15.9329f;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.6701f;
              p.unisonAmount = 0.8837f;
              p.unisonSpreadCents = 27.8007f;
              return p;
          }() },
        { "Carti Bell Pluck (1126)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0874f;
              p.ampRelease = 0.2909f;
              p.ampSustain = 0.0094f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8210f;
              p.glideMs = 32.0228f;
              p.osc2DetuneCents = 10.0819f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Nardo Bell Pluck (1126)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0875f;
              p.ampRelease = 0.2907f;
              p.ampSustain = 0.0095f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8217f;
              p.glideMs = 32.0384f;
              p.osc2DetuneCents = 10.0963f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Brick Wall (1126)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.4800f;
              p.drive = 0.2863f;
              p.filterCutoff = 0.5381f;
              p.glideMs = 75.0644f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.unisonAmount = 0.9266f;
              p.unisonSpreadCents = 29.7857f;
              return p;
          }() },
        { "Travis Hook (1126)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.5200f;
              p.drift = 0.2000f;
              p.filterCutoff = 0.7081f;
              p.glideMs = 115.0654f;
              p.stereoWidth = 0.4200f;
              p.unisonAmount = 0.5567f;
              return p;
          }() },
        { "Trap Knife (1126)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.1496f;
              p.ampSustain = 0.0496f;
              p.crush = 0.1545f;
              p.drive = 0.5255f;
              p.filtEnvAmt = 0.8636f;
              p.filterRes = 0.4859f;
              return p;
          }() },
        { "Whole Drift (1126)", "TRAP", [] {
              auto p = base();
              p.ampSustain = 0.6293f;
              p.chorus = 0.3600f;
              p.filterCutoff = 0.5881f;
              p.glideMs = 145.1140f;
              p.unisonAmount = 0.4889f;
              return p;
          }() },
        { "Southside Sub (1127)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.5077f;
              p.ampSustain = 0.8877f;
              p.drive = 0.3894f;
              p.filterCutoff = 0.3195f;
              p.glideMs = 119.9855f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.9095f;
              return p;
          }() },
        { "Memphis Undertow (1127)", "TRAP", [] {
              auto p = base();
              p.drive = 0.3401f;
              p.filterCutoff = 0.3689f;
              p.osc1Wave = Waveform::saw;
              p.osc2DetuneCents = -15.8413f;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.6689f;
              p.unisonAmount = 0.8701f;
              p.unisonSpreadCents = 27.8007f;
              return p;
          }() },
        { "Carti Bell Pluck (1127)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0846f;
              p.ampRelease = 0.2925f;
              p.ampSustain = 0.0066f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8125f;
              p.glideMs = 31.9471f;
              p.osc2DetuneCents = 10.1476f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Nardo Bell Pluck (1127)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0840f;
              p.ampRelease = 0.2930f;
              p.ampSustain = 0.0060f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8130f;
              p.glideMs = 31.9320f;
              p.osc2DetuneCents = 10.1358f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Brick Wall (1127)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.4800f;
              p.drive = 0.2723f;
              p.filterCutoff = 0.5381f;
              p.glideMs = 74.9071f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.unisonAmount = 0.9123f;
              p.unisonSpreadCents = 29.7857f;
              return p;
          }() },
        { "Travis Hook (1127)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.5200f;
              p.drift = 0.2000f;
              p.filterCutoff = 0.7081f;
              p.glideMs = 114.9062f;
              p.stereoWidth = 0.4200f;
              p.unisonAmount = 0.5423f;
              return p;
          }() },
        { "Trap Knife (1127)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.1444f;
              p.ampSustain = 0.0444f;
              p.crush = 0.1440f;
              p.drive = 0.5130f;
              p.filtEnvAmt = 0.8544f;
              p.filterRes = 0.4744f;
              return p;
          }() },
        { "Whole Drift (1127)", "TRAP", [] {
              auto p = base();
              p.ampSustain = 0.6229f;
              p.chorus = 0.3600f;
              p.filterCutoff = 0.5881f;
              p.glideMs = 144.8613f;
              p.unisonAmount = 0.4748f;
              return p;
          }() },
        { "Southside Sub (1128)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.5090f;
              p.ampSustain = 0.8877f;
              p.drive = 0.4025f;
              p.filterCutoff = 0.3291f;
              p.glideMs = 119.8101f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.9094f;
              return p;
          }() },
        { "Memphis Undertow (1128)", "TRAP", [] {
              auto p = base();
              p.drive = 0.3537f;
              p.filterCutoff = 0.3804f;
              p.osc1Wave = Waveform::saw;
              p.osc2DetuneCents = -16.1778f;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.6701f;
              p.unisonAmount = 0.8916f;
              p.unisonSpreadCents = 28.2090f;
              return p;
          }() },
        { "Carti Bell Pluck (1128)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0874f;
              p.ampRelease = 0.3066f;
              p.ampSustain = 0.0066f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8266f;
              p.glideMs = 31.8316f;
              p.osc2DetuneCents = 9.8316f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Nardo Bell Pluck (1128)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0875f;
              p.ampRelease = 0.3060f;
              p.ampSustain = 0.0060f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8260f;
              p.glideMs = 31.8419f;
              p.osc2DetuneCents = 9.8419f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Brick Wall (1128)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.4800f;
              p.drive = 0.2866f;
              p.filterCutoff = 0.5536f;
              p.glideMs = 74.8613f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.unisonAmount = 0.9320f;
              p.unisonSpreadCents = 30.2160f;
              return p;
          }() },
        { "Travis Hook (1128)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.5200f;
              p.drift = 0.2000f;
              p.filterCutoff = 0.7236f;
              p.glideMs = 114.8621f;
              p.stereoWidth = 0.4200f;
              p.unisonAmount = 0.5620f;
              return p;
          }() },
        { "Trap Knife (1128)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.1496f;
              p.ampSustain = 0.0444f;
              p.crush = 0.1545f;
              p.drive = 0.5274f;
              p.filtEnvAmt = 0.8644f;
              p.filterRes = 0.4859f;
              return p;
          }() },
        { "Whole Drift (1128)", "TRAP", [] {
              auto p = base();
              p.ampSustain = 0.6229f;
              p.chorus = 0.3600f;
              p.filterCutoff = 0.6063f;
              p.glideMs = 144.9072f;
              p.unisonAmount = 0.4916f;
              return p;
          }() },
        { "Southside Sub (1129)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.4994f;
              p.ampSustain = 0.8716f;
              p.drive = 0.3894f;
              p.filterCutoff = 0.3195f;
              p.glideMs = 120.0448f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.9095f;
              return p;
          }() },
        { "Memphis Undertow (1129)", "TRAP", [] {
              auto p = base();
              p.drive = 0.3401f;
              p.filterCutoff = 0.3689f;
              p.osc1Wave = Waveform::saw;
              p.osc2DetuneCents = -16.1778f;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.6689f;
              p.unisonAmount = 0.8888f;
              p.unisonSpreadCents = 28.1587f;
              return p;
          }() },
        { "Carti Bell Pluck (1129)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0756f;
              p.ampRelease = 0.3036f;
              p.ampSustain = 0.0000f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8176f;
              p.glideMs = 32.0819f;
              p.osc2DetuneCents = 9.8316f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Nardo Bell Pluck (1129)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0750f;
              p.ampRelease = 0.3043f;
              p.ampSustain = 0.0000f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8170f;
              p.glideMs = 32.0963f;
              p.osc2DetuneCents = 9.8419f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Brick Wall (1129)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.4800f;
              p.drive = 0.2723f;
              p.filterCutoff = 0.5381f;
              p.glideMs = 75.1195f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.unisonAmount = 0.9263f;
              p.unisonSpreadCents = 30.1139f;
              return p;
          }() },
        { "Travis Hook (1129)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.5200f;
              p.drift = 0.2000f;
              p.filterCutoff = 0.7081f;
              p.glideMs = 115.1204f;
              p.stereoWidth = 0.4200f;
              p.unisonAmount = 0.5563f;
              return p;
          }() },
        { "Trap Knife (1129)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.1352f;
              p.ampSustain = 0.0344f;
              p.crush = 0.1545f;
              p.drive = 0.5130f;
              p.filtEnvAmt = 0.8552f;
              p.filterRes = 0.4859f;
              return p;
          }() },
        { "Whole Drift (1129)", "TRAP", [] {
              auto p = base();
              p.ampSustain = 0.6159f;
              p.chorus = 0.3600f;
              p.filterCutoff = 0.5881f;
              p.glideMs = 145.1607f;
              p.unisonAmount = 0.4836f;
              return p;
          }() },
        { "Southside Sub (1201)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.5077f;
              p.ampSustain = 0.8793f;
              p.drive = 0.3992f;
              p.filterCutoff = 0.3412f;
              p.glideMs = 120.2020f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.9225f;
              return p;
          }() },
        { "Memphis Undertow (1201)", "TRAP", [] {
              auto p = base();
              p.drive = 0.3479f;
              p.filterCutoff = 0.3916f;
              p.osc1Wave = Waveform::saw;
              p.osc2DetuneCents = -15.8413f;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.6837f;
              p.unisonAmount = 0.8779f;
              p.unisonSpreadCents = 28.2090f;
              return p;
          }() },
        { "Carti Bell Pluck (1201)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0846f;
              p.ampRelease = 0.3036f;
              p.ampSustain = 0.0010f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8176f;
              p.glideMs = 32.2124f;
              p.osc2DetuneCents = 10.1476f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Nardo Bell Pluck (1201)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0840f;
              p.ampRelease = 0.3043f;
              p.ampSustain = 0.0017f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8170f;
              p.glideMs = 32.2147f;
              p.osc2DetuneCents = 10.1358f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Brick Wall (1201)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.4800f;
              p.drive = 0.2748f;
              p.filterCutoff = 0.5620f;
              p.glideMs = 75.2160f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.unisonAmount = 0.9148f;
              p.unisonSpreadCents = 30.2160f;
              return p;
          }() },
        { "Travis Hook (1201)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.5200f;
              p.drift = 0.2000f;
              p.filterCutoff = 0.7320f;
              p.glideMs = 115.2160f;
              p.stereoWidth = 0.4200f;
              p.unisonAmount = 0.5448f;
              return p;
          }() },
        { "Trap Knife (1201)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.1444f;
              p.ampSustain = 0.0436f;
              p.crush = 0.1430f;
              p.drive = 0.5140f;
              p.filtEnvAmt = 0.8552f;
              p.filterRes = 0.4844f;
              return p;
          }() },
        { "Whole Drift (1201)", "TRAP", [] {
              auto p = base();
              p.ampSustain = 0.6251f;
              p.chorus = 0.3600f;
              p.filterCutoff = 0.6116f;
              p.glideMs = 145.2083f;
              p.unisonAmount = 0.4723f;
              return p;
          }() },
        { "Southside Sub (1202)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.4993f;
              p.ampSustain = 0.8890f;
              p.drive = 0.3992f;
              p.filterCutoff = 0.3396f;
              p.glideMs = 120.2020f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.9312f;
              return p;
          }() },
        { "Memphis Undertow (1202)", "TRAP", [] {
              auto p = base();
              p.drive = 0.3479f;
              p.filterCutoff = 0.3888f;
              p.osc1Wave = Waveform::saw;
              p.osc2DetuneCents = -15.8413f;
              p.osc2Wave = Waveform::saw;
              p.subLevel = 0.6916f;
              p.unisonAmount = 0.8916f;
              p.unisonSpreadCents = 28.0671f;
              return p;
          }() },
        { "Carti Bell Pluck (1202)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0790f;
              p.ampRelease = 0.3036f;
              p.ampSustain = 0.0094f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8210f;
              p.glideMs = 32.2124f;
              p.osc2DetuneCents = 10.1476f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Nardo Bell Pluck (1202)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.0797f;
              p.ampRelease = 0.3043f;
              p.ampSustain = 0.0095f;
              p.chorus = 0.2800f;
              p.filtEnvAmt = 0.8217f;
              p.glideMs = 32.2147f;
              p.osc2DetuneCents = 10.1358f;
              p.osc2Octave = 1;
              return p;
          }() },
        { "Brick Wall (1202)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.4800f;
              p.drive = 0.2748f;
              p.filterCutoff = 0.5563f;
              p.glideMs = 75.2160f;
              p.osc1Wave = Waveform::saw;
              p.osc2Wave = Waveform::saw;
              p.unisonAmount = 0.9320f;
              p.unisonSpreadCents = 30.1195f;
              return p;
          }() },
        { "Travis Hook (1202)", "TRAP", [] {
              auto p = base();
              p.chorus = 0.5200f;
              p.drift = 0.2000f;
              p.filterCutoff = 0.7263f;
              p.glideMs = 115.2160f;
              p.stereoWidth = 0.4200f;
              p.unisonAmount = 0.5620f;
              return p;
          }() },
        { "Trap Knife (1202)", "TRAP", [] {
              auto p = base();
              p.ampDecay = 0.1436f;
              p.ampSustain = 0.0496f;
              p.crush = 0.1574f;
              p.drive = 0.5140f;
              p.filtEnvAmt = 0.8636f;
              p.filterRes = 0.4896f;
              return p;
          }() },
        { "Whole Drift (1202)", "TRAP", [] {
              auto p = base();
              p.ampSustain = 0.6293f;
              p.chorus = 0.3600f;
              p.filterCutoff = 0.6036f;
              p.glideMs = 145.2083f;
              p.unisonAmount = 0.4916f;
              return p;
          }() },
    };
}

} // namespace pluggva::presets
