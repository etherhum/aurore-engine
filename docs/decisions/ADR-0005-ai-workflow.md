# ADR-0005: AI-assisted workflow and agent architecture

Status: ACCEPTED (2026-08-18)
Amended: 2026-10-06 — current user-authorized architectural-audit reconciliation;
Oh My Pi added as a tool adapter, not a new source of project authority.
Amendment record: [0016 maintenance spec](../../.specify/specs/0016-development-protocol/spec.md).
Amended: 2026-12-03 — human-approved (audit plan E): Claude Code replaces Oh My Pi and OpenCode as the working tool. Layer 2 adapters are now `CLAUDE.md` (imports `AGENTS.md`), `.claude/commands/next.md` (the unchanged `/next` protocol), `.claude/agents/*.md` (the former OpenCode roles) and `.claude/settings.json`. `.omp/`, `.opencode/` and `opencode.json` are removed. Layer 1 (`AGENTS.md`, constitution, `.specify/`) is unchanged and still tool-agnostic; the text below is the original decision.

## Context

Aurore is built primarily through AI-assisted, spec-driven development. The
user works primarily through **opencode**, but also writes code by hand in
JetBrains CLion and may use other AI tools there over the project's
multi-year lifetime.

## Problem

How should agent instructions, roles, and workflow tooling be structured so
they work well in opencode today without locking the project into one
vendor?

## Decision

Two layers:

1. **Tool-agnostic layer (source of truth)**: `AGENTS.md` at the repo root,
   `.specify/memory/constitution.md`, `.specify/specs/**`, `ROADMAP.md`,
   `MILESTONES.md`, `FEATURES.md`, `PROJECT_STATUS.md`, `docs/decisions/**`.
   These are plain Markdown, readable and actionable by *any* AI tool
   (opencode, Claude Code, Cursor, GitHub Copilot Chat in CLion/Rider, or a
   human with no AI tool at all). `AGENTS.md` is also a de facto
   cross-tool convention (recognized by opencode and several other agent
   tools), which is why it is used verbatim rather than a tool-specific
   filename.
2. **Tool-native adapters:** OpenCode's `.opencode/agent/*.md`,
   `.opencode/skill/*/SKILL.md`, and project `opencode.json` wire its
   specialized roles to layer 1. Oh My Pi's `.omp/commands/*.md` provides
   command adapters to the same portable protocol. Adapter presence does
   not confer approval, change architecture, or replace layer 1.

OpenCode agent definitions are OpenCode-specific configuration: Oh My Pi
does **not** automatically discover `.opencode/agent/*.md` as its own
agents. Available harness agents and capabilities must be checked in the
active tool; portable project roles can still be followed by a single
agent or a human. When using CLion/another tool, read `AGENTS.md` and the
`.specify/` tree directly; no OpenCode- or OMP-specific functionality is
required to understand or continue the project.

## Consequences

- No vendor lock-in for the project's memory/process.
- Adapter prompts may repeat portable roles for tool wiring; if they
  drift, the owning tool-agnostic document governs and the adapter must
  be corrected. Commands must report unavailable capabilities honestly,
  not imply automatic cross-tool agent discovery.

## Rejected alternatives

Building the entire process around opencode-specific mechanisms only
(rejected: user explicitly plans to also work in CLion by hand and
possibly with other AI tools).

## Future reconsideration criteria

Revisit if opencode gains/loses relevance in the user's workflow, or if
maintaining two layers proves to create real (not just theoretical) drift.
