# VST testing ops — command center

Operations hub for the **Instruments** monorepo: one pipeline matches [`.github/workflows/build.yml`](../.github/workflows/build.yml), optional Disklordz SaaS smoke, Streamlit UI, and single-plugin fast lanes.

## Purpose

Run the whole product QA loop without manual DAW checks — configure/build, artefact gates, DSP determinism, golden WAV regression, Wave9090 unit tests, pluginval, and (optionally) `disklordz/website` + daw-inbox syntax checks.

## Layout

| Path | Role |
|------|------|
| `business_pipeline.py` | Stage runners + profiles (`ci`, `release`, `factory`, `full`, …). |
| `business_pipeline.py` | Stage runners + profiles (`ci`, `full`, `plugin-quick`, `dsp-only`, `factory`). |
| `run_business.py` | CLI: `python3 vst-testing-ops/run_business.py --profile ci` |
| `app.py` | Streamlit **Operations Command Center** (fleet status + full pipeline). |
| `test_runner.py` | Single-VST pluginval + `error_log.txt` / `--watch`. |
| `my_plugins/` | Drop `.vst3` bundles (gitignored). |
| `bin/` | Optional local `pluginval` binary. |
| `reports/` | Timestamped JSON run history (gitignored). |
| `error_log.txt` | First failing stage tail for agents (gitignored). |
| `last_run_report.json` | Latest pipeline summary (gitignored). |

## Pipeline stages (profile `ci`)

1. **configure** — CMake Release (`g++-12` on Linux)
2. **build** — full monorepo `cmake --build build -j`
3. **artefacts** — JD Upgraded VST3, CLAP, Standalone exist
4. **determinism** — dual `OfflineRender` + `SpectralDiff`
5. **golden** — `tests/golden/verify_golden.sh`
6. **wave9090_tests** — `Wave9090Tests` or `ctest -R Wave9090`
7. **pluginval** — `scripts/vst/run_pluginval.py --default-artefacts`

Profile **`release`** = **`ci`** + **factory_build** → **factory_artefacts** → **factory_pluginval** → **factory_ship** (default ship dir: `build/factory-shipped-vst3/`). Profile **`factory`** runs only the factory stages. Profile **`full`** adds **disklordz_web** and the same factory stages as **`release`**.

## Build & run

**Whole business (CLI, CI parity):**

```bash
python3 vst-testing-ops/run_business.py --profile ci
python3 vst-testing-ops/run_business.py --profile release # ci + factory QA + ship
python3 vst-testing-ops/run_business.py --profile factory # factory only
python3 vst-testing-ops/run_business.py --profile full    # + SaaS + factory
python3 vst-testing-ops/run_business.py --profile ci --with-saas
python3 vst-testing-ops/run_business.py --profile factory --plugin MyPluginName
```

Profile **`factory`**: build `vst/<Name>/` via `tools/build-vst.sh`, artefact gate, pluginval on that bundle only.

**Dashboard:**

```bash
pip install -r vst-testing-ops/requirements.txt
streamlit run vst-testing-ops/app.py
```

**Single-plugin stress only:**

```bash
python3 vst-testing-ops/test_runner.py --install-pluginval
python3 vst-testing-ops/test_runner.py --watch
```

## Data flow

```
run_business.py / app.py
  → business_pipeline.run_pipeline
  → stages (subprocess): cmake, OfflineRender, golden, ctest, run_pluginval.py
  → pass: last_run_report.json | fail: error_log.txt + report
```

## CI

GitHub Actions **Build** job: configure + build, then `run_business.py --profile ci-verify`. Local full parity: `--profile ci`.

## Automation roadmap

| Layer | Status | Next step |
|-------|--------|-----------|
| **Gate on every PR** | `build.yml` → build + `run_business.py --profile ci-verify` | Require **`cmake`** check — [docs/REPO_AUTOMATION.md](../docs/REPO_AUTOMATION.md) |
| **Nightly full business** | [`.github/workflows/nightly-qa.yml`](../.github/workflows/nightly-qa.yml) | `run_business.py --profile full` |
| **Slack on fail** | `ci-slack-notify.yml` + `SLACK_WEBHOOK_URL` | [docs/REPO_AUTOMATION.md](../docs/REPO_AUTOMATION.md) |
| **VST3 DSP via bundle** | Not built | Future: headless host MIDI→WAV through `.vst3` (complement `OfflineRender`) |
| **Dashboard** | Streamlit `app.py` | Optional long-running service on dev machine only |

**Cursor should:** after C++ plugin edits, run `python3 vst-testing-ops/run_business.py --profile ci` (or `dsp-only` for DSP-only diffs); on failure read `vst-testing-ops/error_log.txt`, patch, re-run until green; update golden WAVs only via `tests/golden/refresh_golden.sh` when DSP output intentionally changes.


## Related docs

- [tools/ARCHITECTURE.md](../tools/ARCHITECTURE.md) — offline tools
- [docs/ARCHITECTURE.md](../docs/ARCHITECTURE.md) — JD Upgraded testing
- [disklordz/website/ARCHITECTURE.md](../disklordz/website/ARCHITECTURE.md) — SaaS build
