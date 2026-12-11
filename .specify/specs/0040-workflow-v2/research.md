# Research: 0040 - Workflow v2

Status: baseline prepared by 0039:T001 (2026-12-11). The measured starting point is the [audit](../../../docs/audit/2026-12-codebase-audit.md) section 3 and findings PROC-1 to PROC-13:
- the `/next` start-up costs about 35k tokens;
- CI takes 8.5-9.5 min per code PR;
- about 30% of PRs contain no code;
- evidence lines reach 3-5 KB.

T000 adds the primary references it relies on:
- GitHub Actions `schedule` and `workflow_dispatch`;
- the CTest `LABELS` property and `catch_discover_tests` properties;
- Claude Code slash commands and subagents;
- opencode and Cursor instruction-file discovery.
