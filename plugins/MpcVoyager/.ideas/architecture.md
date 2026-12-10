# MpcVoyager — architecture

**Mono** 3-osc + noise → **ladder LPF** + drive → amp ADSR. Headless JUCE `AudioProcessor` with factory programs; voice count **1**. Targets Linux x86_64 (pluginval) and aarch64 Melodee via `build-vst-aarch64-linux.sh`.

**Modules:** `Source/PluginProcessor.*`, voice/DSP headers, `FactoryPrograms.h`. RT: no alloc in `processBlock`; SmoothedParameter on cutoff/glide where used.

**Verify:** `./tools/build-vst.sh MpcVoyager` · `./scripts/vst/verify-mpc-sample-vst3.sh` on aarch64 bundle.