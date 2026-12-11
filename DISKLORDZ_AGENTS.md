# Disklordz agent fleet (repo-wide)

Company-wide index for **Instruments / Disklordz**. Every Cursor Cloud Agent, Claude Code session, and engineer should discover agents here — not only under `disklordz/agents/`.

| Resource | Purpose |
|----------|---------|
| [PM ADD roster](disklordz/agents/workflows/PM_ADD.md) | Who we are + automation pointers |
| [Agent fleet table](docs/DISKLORDZ_AGENT_FLEET.md) | Activation status + paths |
| [`.github/agents/fleet.json`](.github/agents/fleet.json) | Machine index for CI and tooling |
| [Profit trees](disklordz/agents/profit/) | `agent.md`, `skill.md`, … per agent |
| [GitHub Copilot skills](.github/skills/) | `disklordz-<id>/SKILL.md` |

## Orchestration (read first)

| ID | Role |
|----|------|
| **workflow-automation** | Scaffolds PM ADD + per-agent `automation.yaml` |
| **pm-agent** | Repo-wide fleet governance + scheduled execution checks |

**Fleet size:** 38 agents (includes orchestration).

## Active CI (executing now)

| Workflow | Serves |
|----------|--------|
| `.github/workflows/agent-fleet-governance.yml` | pm-agent, workflow-automation |
| `.github/workflows/agent-fleet-health.yml` | integration-health, pm-agent |
| `.github/workflows/agent-fleet-execute.yml` | pm-agent + executable fleet roles |
| `.github/workflows/scaffold-agent-workflows.yml` | workflow-automation |
| `.github/workflows/disklordz-go-live.yml` | conversion-qa, ops-schema |
| `.github/workflows/rag-reindex.yml` | prompt-coach |
| `.github/workflows/activate-integrations.yml` | ops-schema, integration-health |
| `.github/workflows/airtable-antigravity-handoff.yml` | ship-velocity, airtable-wo-triage |
| `.github/workflows/build.yml` | golden-wav-qa |
| `.github/workflows/synth-forge.yml` | hardware-preset-designer |
| `.github/workflows/audio-plugin-fleet.yml` | audio-business-copilot, plugin-factory-liaison, golden-wav-qa |
| `.github/workflows/audio-coach-daily-nudge.yml` | audio-business-copilot |
| `.github/workflows/audio-plugin-weekly.yml` | audio-business-copilot, plugin-factory-liaison |
| `.github/workflows/autonomous-coding-agent.yml` | autonomous-coding-agent |
| `.github/workflows/antigravity-product-prep-sync.yml` | audio-business-copilot |
| `.github/workflows/vst-preset-daily-batch.yml` | vst-preset-agent |
| `.github/workflows/vst-preset-factory.yml` | vst-preset-agent |

## Regenerate (Workflow Automation + PM Agent)

```bash
./scripts/sync-disklordz-agent-fleet.sh
```

Maintained by `scaffold_workflows.py` — do not hand-edit sections below the marker.

<!-- FLEET_ROSTER_BEGIN -->

- `airtable-wo-triage` — **Airtable WO Triage** (`ci_event`)
- `analytics-interpreter` — **Analytics Interpreter** (`manual_stub`)
- `async-generation` — **Async Generation** (`runtime_inngest`)
- `audio-business-copilot` — **Audio Business Copilot** (`ci_scheduled`)
- `autonomous-coding-agent` — **Autonomous Coding Agent (24/7)** (`ci_scheduled`)
- `billing-ops` — **Billing Ops** (`manual_stub`)
- `churn-winback` — **Churn Win-back** (`manual_stub`)
- `competitive-intel` — **Competitive Intel** (`manual_doc`)
- `conversion-qa` — **Conversion QA** (`ci_manual`)
- `daw-inbox-copilot` — **DAW Inbox Copilot** (`cli_local`)
- `desktop-ops` — **Desktop Ops** (`manual_external`)
- `engine-swap` — **Engine Swap** (`runtime_env`)
- `factory-batch-gpu` — **Factory Batch GPU** (`manual_external`)
- `fraud-abuse` — **Fraud & Abuse** (`runtime_api`)
- `golden-wav-qa` — **Golden WAV QA** (`ci_on_pr`)
- `hardware-preset-designer` — **Hardware Preset Designer** (`ci_on_pr`)
- `integration-health` — **Integration Health** (`ci_scheduled`)
- `lane-workflow` — **Lane Workflow** (`cli`)
- `license-compliance` — **License & Compliance** (`manual_gate`)
- `marketing-glue` — **Marketing Glue** (`manual_stub`)
- `onboarding-concierge` — **Onboarding Concierge** (`runtime_inngest`)
- `ops-schema` — **Ops Schema** (`ci_manual`)
- `plugin-factory-liaison` — **Plugin Factory Liaison** (`ci_scheduled`)
- `pm-agent` — **PM Agent (Fleet ADD)** (`ci_scheduled`)
- `pricing-experiment` — **Pricing Experiment** (`manual_skill`)
- `product-factory` — **Product Factory** (`runtime_api`)
- `prompt-coach` — **Prompt Coach** (`ci_on_push`)
- `referral-affiliate` — **Referral & Affiliate** (`runtime_stripe`)
- `release-notes` — **Release Notes** (`ci_script`)
- `seo-kit-pages` — **SEO Kit Pages** (`runtime_build`)
- `ship-velocity` — **Ship Velocity** (`ci_event`)
- `social-clip-factory` — **Social Clip Factory** (`cli_script`)
- `spec-validator` — **Spec Validator** (`runtime_api`)
- `support-macro` — **Support Macro** (`runtime_api`)
- `v-voyager-ui-designer` — **V Voyager UI Designer** (`manual`)
- `vst-factory-director` — **VST Factory Director** (`manual`)
- `vst-preset-agent` — **VST Preset Agent** (`ci_scheduled`)
- `workflow-automation` — **Workflow Automation** (`ci_on_push`)

<!-- FLEET_ROSTER_END -->
