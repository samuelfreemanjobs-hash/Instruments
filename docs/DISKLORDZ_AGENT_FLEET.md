# Disklordz agent fleet — activation matrix

Repo-wide companion to [DISKLORDZ_AGENTS.md](../DISKLORDZ_AGENTS.md) and [PM ADD](../disklordz/agents/workflows/PM_ADD.md).

| ID | Title | Activation | Primary automation | Skill |
|----|-------|------------|--------------------|-------|
| `airtable-wo-triage` | Airtable WO Triage | `ci_event` | `.github/workflows/airtable-antigravity-handoff.yml` | `.github/skills/disklordz-airtable-wo-triage/SKILL.md` |
| `analytics-interpreter` | Analytics Interpreter | `manual_stub` | `disklordz/agents/workflows/n8n/analytics-weekly-stub.json` | `.github/skills/disklordz-analytics-interpreter/SKILL.md` |
| `async-generation` | Async Generation | `runtime_inngest` | `disklordz/website/src/inngest/functions.ts` | `.github/skills/disklordz-async-generation/SKILL.md` |
| `audio-business-copilot` | Audio Business Copilot | `ci_scheduled` | `.github/workflows/audio-plugin-fleet.yml` | `.github/skills/disklordz-audio-business-copilot/SKILL.md` |
| `autonomous-coding-agent` | Autonomous Coding Agent (24/7) | `ci_scheduled` | `.github/workflows/autonomous-coding-agent.yml` | `.github/skills/disklordz-autonomous-coding-agent/SKILL.md` |
| `billing-ops` | Billing Ops | `manual_stub` | `disklordz/agents/workflows/n8n/billing-ops-stub.json` | `.github/skills/disklordz-billing-ops/SKILL.md` |
| `churn-winback` | Churn Win-back | `manual_stub` | `disklordz/agents/workflows/n8n/churn-winback-stub.json` | `.github/skills/disklordz-churn-winback/SKILL.md` |
| `competitive-intel` | Competitive Intel | `manual_doc` | `docs/DISKLORDZ_ILLUGEN_RESEARCH.md` | `.github/skills/disklordz-competitive-intel/SKILL.md` |
| `conversion-qa` | Conversion QA | `ci_manual` | `.github/workflows/disklordz-go-live.yml` | `.github/skills/disklordz-conversion-qa/SKILL.md` |
| `daw-inbox-copilot` | DAW Inbox Copilot | `cli_local` | `disklordz/daw-inbox/package.json` | `.github/skills/disklordz-daw-inbox-copilot/SKILL.md` |
| `desktop-ops` | Desktop Ops | `manual_external` | `docs/BYTEBOT_SETUP.md` | `.github/skills/disklordz-desktop-ops/SKILL.md` |
| `engine-swap` | Engine Swap | `runtime_env` | `disklordz/integrations/docker-compose.optional.yml` | `.github/skills/disklordz-engine-swap/SKILL.md` |
| `factory-batch-gpu` | Factory Batch GPU | `manual_external` | `disklordz/integrations/engines/README.md` | `.github/skills/disklordz-factory-batch-gpu/SKILL.md` |
| `fraud-abuse` | Fraud & Abuse | `runtime_api` | `disklordz/website/src/lib/rate-limit.ts` | `.github/skills/disklordz-fraud-abuse/SKILL.md` |
| `golden-wav-qa` | Golden WAV QA | `ci_on_pr` | `.github/workflows/build.yml` | `.github/skills/disklordz-golden-wav-qa/SKILL.md` |
| `hardware-preset-designer` | Hardware Preset Designer | `ci_on_pr` | `.github/workflows/synth-forge.yml` | `.github/skills/disklordz-hardware-preset-designer/SKILL.md` |
| `integration-health` | Integration Health | `ci_scheduled` | `.github/workflows/agent-fleet-health.yml` | `.github/skills/disklordz-integration-health/SKILL.md` |
| `lane-workflow` | Lane Workflow | `cli` | `disklordz/integrations/agents/langgraph_spec_flow.py` | `.github/skills/disklordz-lane-workflow/SKILL.md` |
| `license-compliance` | License & Compliance | `manual_gate` | `disklordz/agents/profit/license-compliance/agent.md` | `.github/skills/disklordz-license-compliance/SKILL.md` |
| `marketing-glue` | Marketing Glue | `manual_stub` | `disklordz/agents/workflows/n8n/marketing-glue-stub.json` | `.github/skills/disklordz-marketing-glue/SKILL.md` |
| `onboarding-concierge` | Onboarding Concierge | `runtime_inngest` | `disklordz/website/src/inngest/functions.ts` | `.github/skills/disklordz-onboarding-concierge/SKILL.md` |
| `ops-schema` | Ops Schema | `ci_manual` | `.github/workflows/activate-integrations.yml` | `.github/skills/disklordz-ops-schema/SKILL.md` |
| `plugin-factory-liaison` | Plugin Factory Liaison | `ci_scheduled` | `.github/workflows/audio-plugin-fleet.yml` | `.github/skills/disklordz-plugin-factory-liaison/SKILL.md` |
| `pm-agent` | PM Agent (Fleet ADD) | `ci_scheduled` | `.github/workflows/agent-fleet-governance.yml` | `.github/skills/disklordz-pm-agent/SKILL.md` |
| `pricing-experiment` | Pricing Experiment | `manual_skill` | `.claude/skills/premortem/SKILL.md` | `.github/skills/disklordz-pricing-experiment/SKILL.md` |
| `product-factory` | Product Factory | `runtime_api` | `disklordz/website/src/app/api/factory/batch/route.ts` | `.github/skills/disklordz-product-factory/SKILL.md` |
| `prompt-coach` | Prompt Coach | `ci_on_push` | `.github/workflows/rag-reindex.yml` | `.github/skills/disklordz-prompt-coach/SKILL.md` |
| `referral-affiliate` | Referral & Affiliate | `runtime_stripe` | `STRIPE_PRO_PRICE_ID + coupon` | `.github/skills/disklordz-referral-affiliate/SKILL.md` |
| `release-notes` | Release Notes | `ci_script` | `disklordz/agents/workflows/scripts/release-notes-from-prs.sh` | `.github/skills/disklordz-release-notes/SKILL.md` |
| `seo-kit-pages` | SEO Kit Pages | `runtime_build` | `disklordz/website/next build` | `.github/skills/disklordz-seo-kit-pages/SKILL.md` |
| `ship-velocity` | Ship Velocity | `ci_event` | `.github/workflows/airtable-antigravity-handoff.yml` | `.github/skills/disklordz-ship-velocity/SKILL.md` |
| `social-clip-factory` | Social Clip Factory | `cli_script` | `disklordz/agents/workflows/scripts/social-clip-stub.sh` | `.github/skills/disklordz-social-clip-factory/SKILL.md` |
| `spec-validator` | Spec Validator | `runtime_api` | `disklordz/integrations/agents/pydantic_spec_agent.py` | `.github/skills/disklordz-spec-validator/SKILL.md` |
| `support-macro` | Support Macro | `runtime_api` | `disklordz/website/src/app/api/rag/suggest/route.ts` | `.github/skills/disklordz-support-macro/SKILL.md` |
| `v-voyager-ui-designer` | V Voyager UI Designer | `manual` | `TBD` | `.github/skills/disklordz-v-voyager-ui-designer/SKILL.md` |
| `vst-factory-director` | VST Factory Director | `manual` | `TBD` | `.github/skills/disklordz-vst-factory-director/SKILL.md` |
| `vst-preset-agent` | VST Preset Agent | `ci_scheduled` | `.github/workflows/vst-preset-daily-batch.yml` | `.github/skills/disklordz-vst-preset-agent/SKILL.md` |
| `workflow-automation` | Workflow Automation | `ci_on_push` | `.github/workflows/scaffold-agent-workflows.yml` | `.github/skills/disklordz-workflow-automation/SKILL.md` |

### Activation legend

| Code | Meaning |
|------|---------|
| `ci_scheduled` | GitHub Actions cron runs fleet health / governance |
| `ci_on_push` | Workflow runs when mapped paths change |
| `ci_on_pr` | Plugin / website CI on pull request |
| `runtime_api` | Live on Vercel API routes |
| `runtime_inngest` | Inngest functions in production |
| `manual_stub` | n8n JSON stub — import + secrets required |

Regenerate: `./scripts/sync-disklordz-agent-fleet.sh`
