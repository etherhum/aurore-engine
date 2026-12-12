# Plan: 0040 - Workflow v2 (M39 / Phase 0b-workflow)

Status: COMPLETE (2026-12-12: converged by 0040:T005, which ran the first `/objective` for M40-M41; opened 2026-12-11 by 0040:T000)

## Authority and starting boundary

The [spec](spec.md) owns the requirements; ADR-0038 and its 2026-12-11 amendment own the order and the human's choices. The starting point is main after M38. The current protocol is defined by:
- ADR-0012, ADR-0014 and ADR-0015;
- `.claude/commands/next.md`;
- `scripts/verify_project_state.ps1` and `verify_delivery.ps1`;
- `.github/workflows/ci.yml`;
- the [audit](../../../docs/audit/2026-12-codebase-audit.md) section 4.5.

## Fresh-session recovery

Read PROJECT_STATUS's checkpoint, this spec, the selected task and ADR-0038 (with its amendment). Verify the predecessor's delivery with `scripts/verify_delivery.ps1`.

## Migration rule

The current protocol governs every task until T000's approved texts land and the task that implements each rule is delivered. Each rule switches on in the PR that implements it and is used from the next task. Old ledgers are not rewritten, except where the evidence lint (R4) must trim them.

## T000 decision packet

T000 writes ADR-0039 (workflow v2) and the exact amendment texts: constitution, AGENTS.md, `next.md`, task template, CI policy. It presents them to the human in one batch. It also proposes the evidence length limit (the current rule says about 800 characters) and the status-generation format (front matter or ledger headers).

## Validation protocols

- **V-DOC:**
  - the state checker reports consistent;
  - `-CheckTracked` passes;
  - links resolve.
- **V-SCRIPT:**
  - `scripts/test_*.ps1` cover new or changed scripts;
  - each script runs read-only (or on a scratch branch) against the real repository;
  - `deliver.ps1` is proven by delivering its own task's PR.
- **V-CI:**
  - workflow changes are proven by actual runs: a PR run with the reduced matrix, plus one manually triggered full-matrix run;
  - instruction and script changes require the full protected CI on their PR (AGENTS.md 2bis).
