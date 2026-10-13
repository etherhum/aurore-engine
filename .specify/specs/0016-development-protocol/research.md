# Research: 0016 - Development Protocol Maintenance

## Repository evidence

The read-only audit identified 89 Markdown documents and 182 task records. M12/M13/M14 convergence markers disagreed with global closure. M14's checked T011 explicitly admitted live save/reload verification was not performed. M15's four draft documents existed locally but were not in the Git index.

Recent history confirms M12 closure (`9085168`, merged in `584b369`), M13 closure (`cd55465`, PR #56), and M14 closure (`260de38`, PR #61). These establish delivered-history provenance, not missing runtime validation.

The audit reproduced a CI-style PowerShell formatting loop returning exit 0 after an earlier clang-format invocation returned 1. Immediate per-invocation exit checking returned 1. Temporary inputs were outside the repository and removed.

## Primary tool references

- OMP slash-command discovery/expansion: `omp://slash-command-internals.md`; native project commands are `.omp/commands/*.md`, description frontmatter is supported, unknown slash inputs can fall through as literal prompts, and command files are not continuously watched.
- OMP context loading: `omp://context-files.md`; applicable context is injected, so duplicate instruction imports/trees are unnecessary.
- OMP task-agent discovery: `omp://task-agent-discovery.md`; OpenCode agent files are not native OMP task-agent definitions.
- OpenCode permissions: https://opencode.ai/docs/permissions/#granular-rules-object-syntax ; last matching rule wins. The repository's trailing catch-all shadowed force-push denies.

## Decisions

Prefer explicit Markdown pointers, scoped task evidence, and a small read-only PowerShell checker. Do not replace project memory with chat history, a database, retrieval infrastructure, or an orchestrator. Readiness and consistency are separate: a correctly recorded approval/UI blocker is not a malformed project state.

Keep runtime architecture unchanged while recording current exceptions accurately. Platform sanitizer capability is established from the installed compiler/runtime and official documentation during quality-tooling work, not assumed from preset names. Exact observed results belong in tasks.md and setup documentation.
