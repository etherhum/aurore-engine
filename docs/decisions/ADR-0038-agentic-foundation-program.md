# ADR-0038: The agentic and cross-platform foundation program after M35

Status: ACCEPTED (2026-12-11). This ADR covers product priority, order and scope only. Each stage's design (architecture, public API, renderer, dependencies, formats, protocol) stays gated in that stage's own first task.
Approval evidence: the human's chat request and answers on 2026-12-11, after M35's last PR (#255) merged.
- **Request** (summarized; the original is in French). Use the end of M35 to:
  - audit the whole code base;
  - build tools that cut the agent's test time and context use, for example an ergonomic, agent-compatible editor whose menus and cameras are reachable by scripts;
  - do a "GROS CLEANUP" toward a perfect code base and an architecture suited to large, very realistic simulations on high-end and smaller machines (through future settings), able to receive important features;
  - set up an agentic workflow compatible with Claude Code, opencode and similar tools. The human states milestones or results (volumetric clouds, macOS, animations), an agent researches and creates the tasks and sub-tasks, and the human only types `/next`;
  - make the whole project compatible with macOS.
  - **Endgame:** a user designs an impressive game, ships a feature (for example map generation from Google Earth) or even generates assets from prompts alone.
- **Answers** (AskUserQuestion):
  - order: "Audit puis outils (Recommandé)";
  - macOS approach: "Backend Metal natif";
  - protocol weight: "Je te laisse faire le choix que tu desires le plus adapté a la taille et aux ambitions du projet";
  - cleanup freedom: "Large, avec garde-fous (Recommandé)".
- **Follow-up** (same day): the human's Mac is a MacBook Pro M2 Pro with 16 GB and the latest public macOS. Plugging other graphics APIs (Metal, DirectX) was always a long-term goal. Keeping features in sync between the Windows and macOS versions was delegated to Claude ("je te laisse decider de la meilleure solution").

**Amended:** 2026-12-11 by 0039:T001, the human's disposition of the audit (see Amendment below).

Amends: [ADR-0032](ADR-0032-nature-atmosphere-priority.md), which ordered the nature block. This program runs before the deferred M36/M37/M25 and the other roadmap phases. [ROADMAP](../../ROADMAP.md) holds the stage table.

## Context

M30-M35 delivered a playable character in a realistic outdoor scene: sky, fog, terrain, vegetation. Each task costs a large amount of agent context:
- the start-up reads about 40-60k tokens (AGENTS.md 14.4);
- ledgers and status files carry multi-KB lines;
- every GPU or UI check needs a human or a live editor run with log inspection (KI-0001).

The engine is Windows-only: a Win32 platform layer, GameInput and a single Vulkan backend. The human wants to work from a Mac too, and wants future features to land quickly and almost autonomously.

## Problem

Order the work so that each step lowers the cost of the next. The program must keep the repository's approval gates while lightening its bookkeeping, and must add a second graphics backend without the two platforms drifting apart.

## Options

- **Order.**
  - Audit, then agent tooling, workflow, cleanup, macOS, UI (recommended, chosen).
  - macOS first.
  - Cleanup first.
- **macOS.**
  - MoltenVK + SDL3, which keeps one Vulkan backend (offered as recommended).
  - A native Metal backend (chosen).
  - Mac for editing code only.
- **Protocol.**
  - Lighten strongly.
  - Lighten a little.
  - Restart from zero.
  - The human delegated the choice.
- **Cleanup.**
  - Broad with guardrails (recommended, chosen).
  - Total.
  - Conservative.
- **Platform sync.**
  - Two backlogs, one per platform.
  - One backlog with enforced parity (chosen, see Decision 4).

## Decision

1. **The program** runs after M35, in this order. Milestone numbers M38+ (M36/M37 stay reserved for clouds and particles); phase `0b` is the agentic and cross-platform foundation.
   1. **M38, audit** (feature 0039, phase `0b-audit`): a read-only audit of the whole code base, its build, tests, CI and protocol. Its outcome is a prioritized report and a re-planned program.
   2. **Agent tooling** (`0b-tooling`):
      - an editor command layer reachable from outside, exposed as an MCP server: menus, camera, scene, entities, Play, captures, logs;
      - a headless or scenario-replay mode with reference-image comparison;
      - a generated code map.
   3. **Workflow v2** (`0b-workflow`): objective, then research and decisions, then milestone and tasks, then `/next`. It also brings the lighter protocol of Decision 3.
   4. **Architecture and cleanup** (`0b-architecture`, likely several milestones):
      - module boundaries;
      - an RHI ready for several backends;
      - job and threading foundations;
      - quality settings and profiles, from small machines to the human's RX 7900 XTX.
   5. **Cross-platform base** (`0b-crossplatform`):
      - macOS build, presets and dependencies;
      - a platform layer behind an interface;
      - tests passing on the Mac.
      - The windowing and input choice (SDL3 or Cocoa) is gated in this stage.
   6. **Native Metal backend** (`0b-metal`, several milestones): up to parity with the delivered renderer (sky, fog, terrain, vegetation).
   7. **Editor UI rewrite** (`0b-editor-ui`), built on the command layer.

   The M38 audit may split, merge or reorder stages 2-7. That change is presented to the human and recorded here as an amendment; it does not take effect silently.
2. **Cleanup scope:** broad with guardrails. Modules, internal APIs and formats may change when three conditions hold:
   - existing scenes migrate;
   - tests stay green;
   - each large structural change gets an ADR the human approves.
3. **Protocol weight is Claude's call**, delegated by the human, and is designed and recorded in the workflow stage. The intent today:
   - keep one branch, one PR and current-head CI per task, plus the real-hardware GPU/UI acceptance and the human approval gates;
   - generate state and rollups by script instead of maintaining them by hand;
   - keep evidence to links (PR, run, log path);
   - allow larger coherent tasks.

   Until that stage changes it, the current protocol (ADR-0014, ADR-0015, `.claude/commands/next.md`) applies unchanged.
4. **Backend parity:** one backlog for all platforms, not one per platform. Parity is enforced by four mechanisms:
   - an RHI capability contract: each backend declares what it supports, and the engine chooses a fallback when a capability is missing;
   - a backend conformance suite: the same rendering scenarios, compared against reference images, run on every backend;
   - a feature × backend parity matrix generated from that suite;
   - a rendering definition of done: a feature is implemented on every active backend, or the gap is recorded with a catch-up task.

   Shaders stay single-source Slang. The design is gated in the architecture and Metal stages, and later backends (such as DirectX) use the same contract.
5. **Mac target:** an Apple M2 Pro with 16 GB of unified memory, the latest public macOS, Metal 3/4 class, no hardware ray tracing. It gets its own quality profile. Hosted CI runners cannot prove Metal rendering, so Metal GPU acceptance runs on the human's Mac (live, or later through a self-hosted runner), the same way the RX 7900 XTX does for Vulkan today.
6. **Later features:** the endgame features (prompt-generated assets, real-world map import, game-making workflows) are ordinary features after the program. Each is approved in its own milestone.

## Consequences

- Engine features (clouds, particles, spotlights, the reference scene, animation) wait until the program ends or the human reorders it.
- Metal is the costliest path: it doubles backend work. The RHI cleanup must come first, and every later rendering feature pays the parity rule.
- The audit's report becomes the basis for the cleanup and tooling tasks. It describes one revision and must be re-verified when used.

## Rejected alternatives

- **MoltenVK:** rejected by the human in favour of native Metal. It may come back only as a temporary bridge, and only with a new approval.
- **Two platform backlogs:** rejected because they drift. Tests enforce parity instead.
- **Starting the cleanup before the audit:** it would have no prioritized evidence.

## Future reconsideration criteria

- The audit shows a different order would be cheaper.
- Metal parity costs much more than expected.
- The human reprioritizes engine features.
- A new agent tool changes what the workflow needs.

## Amendment (2026-12-11, 0039:T001): disposition of the audit

The human was shown the [audit](../audit/2026-12-codebase-audit.md) and answered these questions (AskUserQuestion, 2026-12-11):

1. *Lighten the protocol (M39) before the agent tooling, changing the order above?* Answer: "Protocole d'abord (Recommandé)".
   - Decision 1 is re-ordered:
     - **M39** workflow v2 (`0b-workflow`, feature 0040);
     - **M40-M41** agent tooling (`0b-tooling`);
     - **M42-M45** architecture and cleanup (`0b-architecture`);
     - **M46** cross-platform base (`0b-crossplatform`);
     - **M47-M49** native Metal (`0b-metal`);
     - **M50** editor UI (`0b-editor-ui`).
   - Numbers after M39 stay provisional.
   - The audit's section 7 lists each stage's findings.
2. *How should an objective's decisions be validated with the future `/objective`?* Answer: "Un lot par objectif (Recommandé)".
   - The agent researches an objective and asks all of its design decisions in one batch at the start.
   - `/next` then runs the tasks without asking again, unless something unforeseen changes an approved design. A material deviation, a destructive action or anything outside the approved batch still stops for approval (AGENTS.md section 7).
   - This replaces the per-milestone T000 gate for objectives planned through `/objective`. It is built in M39.
3. *Reduce the per-PR CI and move the rest to a nightly run?* Answer: "Réduire + nightly (Recommandé)".
   - **Each PR runs:** msvc-debug, Tidy on changed files, format, one sanitizer and the state checks.
   - **The full matrix runs:** nightly, and before a milestone closes.
   - A Release or UBSan regression may surface a day later. The nightly run's failures become the next task's blocker.
   - Built in M39.
4. *Remove the three stale `.claude/worktrees` and their `claude/*` branches?* Answer: "Oui, supprimer".
   - The worktrees were clean and their branches merged.
   - They were removed with `git worktree remove` and `git branch -d` on 2026-12-11. This was a local action, not part of the repository.

Unchanged: Decisions 2-6. The protocol principles stay delegated to Claude (Decision 3) and are written in M39's first task. That task stays an approval checkpoint, because it amends the constitution.

### Amendment of 2026-12-24

At `/objective M48` the human joined M49 to M48: "M48 and M49 together" ([ADR-0052](ADR-0052-mac-editor-and-image-parity.md)). M48 completes native Metal.

The same day the human closed the gap in the numbers ("vu que M49 existe plus c'est logique de la remplacer par M50"): the editor UI is M49 and the simplified plants of [ADR-0053](ADR-0053-plant-levels-of-detail.md) are M50. In older texts, M49 is a part of Metal and M50 the editor UI.
