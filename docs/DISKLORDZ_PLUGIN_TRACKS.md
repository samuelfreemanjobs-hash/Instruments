# Disklordz plugin tracks (Plugin Lab)

**PM:** Airtable · **JUCE factory implementer:** `cursor-v-voyager` (Cursor Cloud) · **HISE sketch lane (D):** Antigravity (local Windows) · **Advisory:** Grok Plugin team  

**HISE sketch lane:** [HISE_ANTIGRAVITY_LANE.md](HISE_ANTIGRAVITY_LANE.md) (handoff) · [HISE_SKETCH_LANE.md](HISE_SKETCH_LANE.md) (full) — **Business Planner + Marketing** gate every customer-facing SKU.

**DiskLordz Audio (CHORD ENGINE / DPF):** Commercial plugin line — [DISKLORDZ_MASTER_PLAN.md](DISKLORDZ_MASTER_PLAN.md) · operator agent **`audio-business-copilot`** · VST implementation stays on **Cursor factory** track.

## Tracks on `main` today

| Track | Product | Path | Stack | Priority |
|-------|---------|------|-------|----------|
| **C** | **JD Upgraded** | `Source/` | JUCE VST3 + CLAP | Maintenance + CI |
| **E** | **V Voyager** (Plugin Factory SKU) | [plugin-factory/plugins/moog-voyager/](../plugin-factory/plugins/moog-voyager/) | JUCE VST3 + Standalone | **P2** — `cursor-v-voyager`; [PM doc](V_VOYAGER_PM.md) |
| **C2** | **SP-1200 Drumulator** | [SP1200/](../SP1200/) | JUCE Standalone + VST3 | Disklordz grit / screw lane; spec [SP1200_STANDALONE_SPEC.md](SP1200_STANDALONE_SPEC.md) |
| **D** | **HISE sketch** (rompler / sampler SKUs) | [hise-sketch/](../hise-sketch/) | HISE → VST3 (local) | **P3** — Antigravity; does not consume Cursor WIP unless port WO |

Junova-X and NovaDrum (JUCE / iPlug2 factory tracks A–B) are documented on the Junova handoff branch / open PRs — merge those before expecting paths under `Junova-X/` and `vst-tr808/`.

## Track D rules

1. Experiments run in parallel with JUCE factory work when **Planner + Marketing** approve.
2. Process row `DL-LANE-HISE-SKETCH` in Airtable is **not** a store product; each shipped SKU gets its own `product_id`.
3. Work order prefix: **`[Plugin][HISE]`** · owner agent: **`antigravity-hise`**.

## WIP (Factory Manager)

Max **2** Cursor implementation WOs on JUCE/repo work. HISE sketches are excluded unless a **JUCE port** work order is opened.
