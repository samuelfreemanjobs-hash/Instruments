# Factory presets (500)

Programs are **four-tone stacks**. Use the in-plugin **Preset Browser** (search + category), host program change, or prev/next inside the browser.

| Index range | Category |
|-------------|----------|
| 0–49 | EP / Rhodes / JD-style keys |
| 50–99 | Pads |
| 100–149 | Bass |
| 150–199 | Vaporwave (market names, e.g. *Palm Mall Stack*, *Chrome Lobby EP*) |
| 200–249 | 80s R&B |
| 250–299 | 90s R&B |
| 300–349 | Elite sound design |
| 350–399 | Trap (MPC / 808 packs) |
| 400–449 | Phonk |
| 450–499 | Lo-Fi / MPC Pack |

See [PRESET_FACTORY_500.md](PRESET_FACTORY_500.md) and [STITCH_UI_BRIEF.md](STITCH_UI_BRIEF.md).

Daily-batch **Active Agent** seeds (from `ActiveAgentSeeds.cpp`) overlay the first slots in the WAVE-9090 factory bank after procedural generation.

## Per-tone mute

- **tone1Mute … tone4Mute** (or **M1–M4** in UI): silences that tone; level sliders are unchanged.
- Useful for auditioning a single layer in a stack.

## State save

DAW projects store APVTS parameters plus **currentProgram** in the plugin state blob.

## `.jdpreset` files

- **Export / Import** buttons in the plugin UI, or headless: `ExportPreset out.jdpreset 42`
- XML `ValueTree` with all APVTS parameters and `currentProgram`
- Not a substitute for Roland SysEx ([SYSEX.md](SYSEX.md))

**Curated factory programs:** indices **0**, **24**, **48**, **64**, **80**, and **112** use hand-tuned layers (names suffixed `(curated)`).

## External ROM (development)

Set `JDUPGRADED_ROM_PATH` to a `jdupg_cleanroom.rom` file (JDUPGROM v2) to replace the embedded bank at startup.