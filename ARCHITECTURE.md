# Instruments repository — architecture index

This monorepo hosts **JD Upgraded** and supporting **offline tools**. Agents should read this file first, then the product-specific `ARCHITECTURE.md` for the code they touch.

## Products

| Product | Doc | CMake targets |
|---------|-----|----------------|
| **JD Upgraded** (VST3 + CLAP + standalone synth) | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) · [Source/UI/ARCHITECTURE.md](Source/UI/ARCHITECTURE.md) | `JDUpgraded_VST3`, `JDUpgraded_CLAP`, `JDUpgraded_Standalone` |
| **Junova-X** (JUCE VST3 + CLAP) | [Junova-X/ARCHITECTURE.md](Junova-X/ARCHITECTURE.md) · [REPO_HANDOFF.md](Junova-X/REPO_HANDOFF.md) | `JunovaX_VST3`, `JunovaX_Standalone`, `JunovaX_CLAP` |
| **Offline tooling** (ROM gen, render, regression) | [tools/ARCHITECTURE.md](tools/ARCHITECTURE.md) | `GenerateCleanroomRom`, `OfflineRender`, `SpectralDiff` |
| **SynthForge** (hardware preset workstation) | [tools/synth-forge/ARCHITECTURE.md](tools/synth-forge/ARCHITECTURE.md) | `pytest tests -v` · `uvicorn synth_forge.main:app --port 8000` in `tools/synth-forge/` |
| **Black Friday Madness** (AI shopping intelligence PWA) | [tools/deal-hunter/ARCHITECTURE.md](tools/deal-hunter/ARCHITECTURE.md) | `npm run dev` in `tools/deal-hunter/` |
| **VST testing ops** (pluginval command center) | [vst-testing-ops/ARCHITECTURE.md](vst-testing-ops/ARCHITECTURE.md) | `python3 vst-testing-ops/run_business.py --profile ci` · `streamlit run vst-testing-ops/app.py` |
| **HISE sketch lane** (rompler / sampler R&D) | [docs/HISE_ANTIGRAVITY_LANE.md](docs/HISE_ANTIGRAVITY_LANE.md) · [hise-sketch/ARCHITECTURE.md](hise-sketch/ARCHITECTURE.md) | HISE local export (Antigravity); not in root CMake |
| **Disklordz** (package index) | [disklordz/ARCHITECTURE.md](disklordz/ARCHITECTURE.md) · [docs/ROADMAP.md](docs/ROADMAP.md) | `./scripts/run-agent-fleet-now.sh` |
| **Disklordz Drum SaaS** (web) | [disklordz/website/ARCHITECTURE.md](disklordz/website/ARCHITECTURE.md) · [docs/DISKLORDZ_SAAS_V0.md](docs/DISKLORDZ_SAAS_V0.md) · [docs/DISKLORDZ_GO_LIVE.md](docs/DISKLORDZ_GO_LIVE.md) | `npm run build` in `disklordz/website/` |
| **Junova-X landing** | [disklordz/junova-x-landing/ARCHITECTURE.md](disklordz/junova-x-landing/ARCHITECTURE.md) | `npm run build` in `disklordz/junova-x-landing/` |
| **Disklordz sound factory** | [disklordz/sound-factory/ARCHITECTURE.md](disklordz/sound-factory/ARCHITECTURE.md) | `python3 disklordz/sound-factory/scripts/generate_kit.py` |
| **Disklordz DAW inbox** (WO-016) | [disklordz/daw-inbox/ARCHITECTURE.md](disklordz/daw-inbox/ARCHITECTURE.md) | `npm start` in `disklordz/daw-inbox/` |
| **DiskLordz Audio Command** (business PWA) | [disklordz/audio-command/ARCHITECTURE.md](disklordz/audio-command/ARCHITECTURE.md) · [docs/DISKLORDZ_MASTER_PLAN.md](docs/DISKLORDZ_MASTER_PLAN.md) | `audio-business-copilot` agent + PWA |
| **DiskLordz Audio** (CHORD ENGINE / DPF) | [DiskLordz-Audio/ARCHITECTURE.md](DiskLordz-Audio/ARCHITECTURE.md) · [MILESTONE_001_FACTORY.md](DiskLordz-Audio/MILESTONE_001_FACTORY.md) | Factory implements VST3 in `DiskLordz-Audio/Products/ChordEngine/` |
| **Disklordz RAG** (prompt knowledge) | [disklordz/rag/ARCHITECTURE.md](disklordz/rag/ARCHITECTURE.md) · [docs/RAG_AND_INTELLIGENT_AUTOMATION.md](docs/RAG_AND_INTELLIGENT_AUTOMATION.md) | `python3 disklordz/rag/scripts/chunk_corpus.py` |
| **Hermes toolkit** (agent seats CLI) | [disklordz/hermes/ARCHITECTURE.md](disklordz/hermes/ARCHITECTURE.md) · [docs/HERMES_SEATS.md](docs/HERMES_SEATS.md) | `python3 disklordz/hermes/scripts/hermes_tool.py` |
| **Disklordz OS / SOPs** | [disklordz/ops/ARCHITECTURE.md](disklordz/ops/ARCHITECTURE.md) · [docs/HERMES_SOP_OPERATIONS.md](docs/HERMES_SOP_OPERATIONS.md) | `python3 disklordz/hermes/scripts/hermes_tool.py sop audit` |
| **Hyperresearch** | [docs/HERMES_HYPERRESEARCH.md](docs/HERMES_HYPERRESEARCH.md) | `python3 disklordz/research/scripts/hyperresearch.py` |
| **Disklordz integrations** (35 OSS refs) | [disklordz/integrations/ARCHITECTURE.md](disklordz/integrations/ARCHITECTURE.md) · [docs/DISKLORDZ_OPEN_SOURCE_REFERENCES.md](docs/DISKLORDZ_OPEN_SOURCE_REFERENCES.md) | `./scripts/setup-open-source-integrations.sh` |
| **Disklordz agent fleet** (31 agents, repo-wide) | [DISKLORDZ_AGENTS.md](DISKLORDZ_AGENTS.md) · [disklordz/agents/workflows/PM_ADD.md](disklordz/agents/workflows/PM_ADD.md) · [disklordz/agents/ARCHITECTURE.md](disklordz/agents/ARCHITECTURE.md) | `./scripts/run-agent-fleet-now.sh` |
| **META LLM charter** | [disklordz/agents/charter/ARCHITECTURE.md](disklordz/agents/charter/ARCHITECTURE.md) · [CLAUDE.md](CLAUDE.md) | `./scripts/sync-meta-llm-charter.sh` |
| **Antigravity ↔ Cursor bridge** | [disklordz/antigravity/ARCHITECTURE.md](disklordz/antigravity/ARCHITECTURE.md) | `./scripts/antigravity-bridge/antigravity-bridge.sh` |
| **WAVE-9090** (sampleless trap wavetable synth) | [Wave9090/ARCHITECTURE.md](Wave9090/ARCHITECTURE.md) | `Wave9090_VST3`, `Wave9090_Standalone`, `Wave9090Tests` |
| **Plugg VA** (virtual-analog trap/plugg synth) | [PluggVA/ARCHITECTURE.md](PluggVA/ARCHITECTURE.md) | `PluggVA_VST3`, `PluggVA_Standalone`, `PluggVATests` |
| **Prophet Rev2 Trap** (8-voice analog-style VST3) | [ProphetRev2Trap/ARCHITECTURE.md](ProphetRev2Trap/ARCHITECTURE.md) | `ProphetRev2Trap` |
| **SP-1200 Drumulator** (standalone + VST3 sampler) | [SP1200/ARCHITECTURE.md](SP1200/ARCHITECTURE.md) · [docs/SP1200_HANDOFF.md](docs/SP1200_HANDOFF.md) | `SP1200_Standalone`, `SP1200_VST3`, `ctest -R SP1200` |
| **Auto Sampler** (MPC-style multisample capture + export) | [AutoSampler/ARCHITECTURE.md](AutoSampler/ARCHITECTURE.md) | `AutoSampler_VST3`, `AutoSamplerBatchExport`, `ctest -R AutoSampler` |
| **NovaDrum** (TR-808 class) | [vst-tr808/REPO_HANDOFF.md](vst-tr808/REPO_HANDOFF.md) | Spec / handoff — [plugin tracks](docs/DISKLORDZ_PLUGIN_TRACKS.md) |
| **DiskLordz 808 Lab** (lanes, sprint kits, MPC500 workflow) | [docs/disklordz/808-LAB.md](docs/disklordz/808-LAB.md) · [disklordz/website/](disklordz/website/) | `npm run export:sprint-1-5` in `disklordz/website/` |
| **DiskLordz Phonk Box** (PC phonk engine) | [disklordz/phonk-box/ARCHITECTURE.md](disklordz/phonk-box/ARCHITECTURE.md) | `python phonk_engine.py --self-test` in `disklordz/phonk-box/engine/` |
| **MPC Renaissance dedicated box** (pseudo-standalone host) | [renaissance-box/ARCHITECTURE.md](renaissance-box/ARCHITECTURE.md) · [docs/MPC_RENAISSANCE_DEDICATED_BOX.md](docs/MPC_RENAISSANCE_DEDICATED_BOX.md) | `pip install -e renaissance-box/host` · `python sidecar.py` |
| **Songwriting engine** (MIDI composition + MPC500 export) | [songwriting-engine/README.md](songwriting-engine/README.md) | `python -m songwriting.cli check` in `songwriting-engine/` |
| **DRUMSMITH** (kit agent + native C++20 renderer) | [claude/drumsmith/ARCHITECTURE.md](claude/drumsmith/ARCHITECTURE.md) | `python3 claude/drumsmith/scripts/self_test.py` · `cmake -S claude/drumsmith/native -B …` |

## Repository layout

```
Source/          JD Upgraded (JUCE) processor, DSP, assets, preset import
Junova-X/        Junova-X synth (JUCE) — see REPO_HANDOFF.md
AutoSampler/     MPC-style multisample capture (JUCE VST3 + mega-bank CLI)
SP1200/          SP-1200-style standalone sampler (JUCE)
hise-sketch/     HISE / Antigravity projects (optional imports)
disklordz/       Drum SaaS (`website/`) and sound-factory scripts
vst-juno106/     Deprecated iPlug2 path pointer; reference during port
Junova-X/sandbox/win32-vst-host/  Wine win32 VST2 sandbox for legacy reference DLLs (optional)
vst-tr808/       NovaDrum / 808-class spec (iPlug2, future)
tools/           CLI binaries (link JUCE / plugin static lib)
tools/synth-forge/  Python SynthForge preset workstation (FastAPI)
docs/            User and agent docs (SYSEX, ROM, phases, handoff)
tests/golden/    manifest.tsv + golden WAVs; verify_golden.sh / refresh_golden.sh
```

## Build (all targets)

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j
```

## CI

[`.github/workflows/build.yml`](.github/workflows/build.yml): configure, build, then `python3 vst-testing-ops/run_business.py --profile ci-verify`. Nightly: [`nightly-qa.yml`](.github/workflows/nightly-qa.yml). Setup: [docs/REPO_AUTOMATION.md](docs/REPO_AUTOMATION.md).

Optional Slack: CI ([`ci-slack-notify.yml`](.github/workflows/ci-slack-notify.yml)), Antigravity inbox ([`antigravity-inbox-slack.yml`](.github/workflows/antigravity-inbox-slack.yml)), Airtable handoff ([`airtable-antigravity-handoff.yml`](.github/workflows/airtable-antigravity-handoff.yml)) — configure with [`scripts/setup-disklordz-integrations.sh`](scripts/setup-disklordz-integrations.sh).

**Cursor / agents:** [docs/HERMES_QUICKSTART.md](docs/HERMES_QUICKSTART.md) · [docs/CURSOR_AGENT_PLAYBOOK.md](docs/CURSOR_AGENT_PLAYBOOK.md) · [docs/AGENTIC_PROJECT_STANDARDS.md](docs/AGENTIC_PROJECT_STANDARDS.md) · **finish products** [docs/PRODUCT_FINISH_PLAYBOOK.md](docs/PRODUCT_FINISH_PLAYBOOK.md) · **Operator autopilot** [docs/OPERATOR_AUTOPILOT.md](docs/OPERATOR_AUTOPILOT.md) · **Roadmap & progress** [docs/ROADMAP.md](docs/ROADMAP.md) · SaaS roadmap [docs/DISKLORDZ_ILLUGEN_RESEARCH.md](docs/DISKLORDZ_ILLUGEN_RESEARCH.md) · optional desktop agent [docs/BYTEBOT_SETUP.md](docs/BYTEBOT_SETUP.md).

## Documentation policy

Every product must maintain an `ARCHITECTURE.md` — see [.cursor/rules/architecture-documentation.mdc](.cursor/rules/architecture-documentation.mdc).
