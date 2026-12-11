# Spec: 0039 - Agentic foundation audit (M38 / Phase 0b-audit)

Status: IN_PROGRESS (2026-12-11: T000 delivered (PR#256); T001 converges M38 with the human's re-plan; opened by 0039:T000 after M35's verified delivery; program and scope approved by the human, [ADR-0038](../../../docs/decisions/ADR-0038-agentic-foundation-program.md))

## Purpose and ownership

First stage of the agentic and cross-platform foundation program (ADR-0038). It audits the whole repository and turns the findings into a re-planned program:
- the code and architecture;
- build, tests and CI;
- portability to macOS and Metal;
- the agent's working cost (context, time, bookkeeping).

[ROADMAP](../../../ROADMAP.md) owns the program order; [MILESTONES](../../../MILESTONES.md) owns stage order; [PROJECT_STATUS](../../../PROJECT_STATUS.md) owns the checkpoint; [FEATURES](../../../FEATURES.md) owns F3901. This spec owns requirements; the [plan](plan.md) owns execution; [tasks](tasks.md) owns task state and evidence.

## Product approval source

The human's 2026-12-11 request and answers, quoted in ADR-0038: "Audit puis outils (Recommandé)", "Backend Metal natif", "Large, avec garde-fous (Recommandé)", protocol weight delegated to Claude, one parity-enforced backlog delegated to Claude.

## Requirements

- R1: Record the program, its approvals and order (ADR-0038, ROADMAP, MILESTONES, FEATURES), and close M35 from its verified delivery.
- R2: Audit, read-only, every engine module, the shaders, the editor, samples, tests, build, CI, scripts and the agent protocol. Each finding has a severity, evidence (file and line, or a measured number), a recommendation and an effort size.
- R3: The audit answers the program's questions:
  - multi-backend (Metal) readiness of the RHI and the renderer;
  - macOS portability of platform, build and dependencies;
  - module layering and scalability (threading, memory, streaming, large worlds, quality settings);
  - editor automation readiness (command layer, automation server);
  - the agent's token and time cost per task, and which protocol parts to keep, generate or drop.
- R4: Publish the audit as a durable report under `docs/audit/`. The report holds a findings table, quick wins, and a proposed re-planned stage list for ADR-0038 stages 2-7, with the first milestone of each.
- R5: Present the re-planned program and the audit's material decisions to the human, record the answers exactly, and prepare the next stage's bundle (spec, plan, research, tasks).

## Architecture approval boundary

The audit changes no source code, build, dependency, format or protocol rule. Every structural recommendation is a proposal until the human approves it in R5 or in the gate task of the stage that owns it.

## Bounded non-goals

- No refactoring, tooling or protocol change in this feature.
- No macOS or Metal code.
- No re-validation of delivered milestones.

## Feature exit criteria

- R1-R4 are delivered by T000.
- R5's human disposition is recorded and the next stage's bundle is prepared by T001.
- M38 converges in T001.
