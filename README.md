# Aurore Engine

Aurore is a from-scratch, C++23, Vulkan-first game engine developed as a
long-term (multi-year) portfolio project, built with heavy AI assistance
under a strict spec-driven, research-first engineering process.

See `PROJECT_STATUS.md` for the active task/checkpoint and `MILESTONES.md`'s
execution index for current delivery/acceptance state. This README does not
duplicate live status.

## Start here

- `.specify/memory/constitution.md` — the project's non-negotiable rules.
- `AGENTS.md` — operating manual for any AI agent (or human) working here.
- `ROADMAP.md` — long-term direction and phase dependency graph.
- `MILESTONES.md` — concrete milestone definitions.
- `FEATURES.md` — global feature catalog.
- `PROJECT_STATUS.md` — current state, blockers, next allowed tasks.
- `docs/decisions/` — Architecture Decision Records (ADRs).
- `docs/setup/` — Windows development environment setup.
- `docs/architecture/overview.md` — current subsystem-contract navigation.
- `.omp/commands/next.md` — conservative one-task resume protocol.

## Resume development

Start OMP from the repository root in a fresh session, verify `/next` is
listed, then invoke it. It reads repository state, recovers/selects one
task, checks approval/acceptance, validates/publishes only owned work, and
stops. Other tools can follow the same Markdown protocol through
`AGENTS.md`; unqualified "go"/"continue" means that protocol, not an
invitation to invent scope. Unknown OMP slash input can fall through as
ordinary text, so command discovery must be verified.

Run `pwsh -NoProfile -File scripts/verify_project_state.ps1` for read-only
state consistency. Add `-RequireReady` to reject a correctly recorded
blocked checkpoint, or `-CheckTracked` to verify durable feature files are
in Git. Quality/environment procedures are in `docs/setup/`.

## Repository is the memory

This project assumes no continuity of conversation with any AI tool.
Anyone (human or agent) should be able to clone this repository and
understand what Aurore is, why it's architected the way it is, where the
project stands, and what's next — entirely from the files above.

## License

Private repository. License to be decided before any public release
(see `PROJECT_STATUS.md`).
