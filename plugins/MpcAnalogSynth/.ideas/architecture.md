# MpcAnalogSynth — architecture

Headless **6-voice** dual-osc polysynth: SVF lowpass, ADSR, factory programs. JUCE `Synthesiser` voice pool; `MPC_VST3_HEADLESS=ON` skips editor.

**Targets:** Linux x86_64 (pluginval) · aarch64 Melodee (`build-vst-aarch64-linux.sh`). **Verify:** `verify-mpc-sample-vst3.sh`.