# SoulSessions70 — parameters

Melodee / MPC port would map **K1–K3** to cutoff, envelope auto-wah depth, and rotary/chorus mix. Desktop Play SKU uses the standard dual-layer macro set.

### Macros

| ID | UI label | Range |
|----|----------|-------|
| `macro_tone` | Tone | 0..1 |
| `macro_autowah` | Auto-Wah | 0..1 |
| `macro_rotary` | Rotary / Chorus | 0..1 |
| `macro_grit` | Tube Grit | 0..1 |
| `macro_phaser` | Phaser | 0..1 |
| `macro_swell` | Swell | 0..1 |
| `macro_tape` | Tape Echo | 0..1 |
| `macro_spring` | Spring Reverb | 0..1 |

### Layer A (tonewheel / clav)

`layerA_engine` (B3 / Clav), `layerA_drawbars` or `layerA_clav_model`, `layerA_level`, `layerA_pan`

### Layer B (strings / brass)

`layerB_strings`, `layerB_brass`, `layerB_level`, `layerB_pan`

### Filter & env

`cutoff`, `res`, `filt_env_a/d/s/r`, `autowah_sense`, `amp_a/d/s/r`

### Master FX

`leslie_mix`, `phaser_mix`, `delay_mix`, `reverb_mix`, `master_level`