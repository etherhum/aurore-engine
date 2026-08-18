# ADR-0005: AI-assisted workflow and agent architecture

Status: ACCEPTED (2026-08-18)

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
2. **opencode-native layer** (`.opencode/agent/*.md`, `.opencode/skill/*/
   SKILL.md`, project `opencode.json`): gives opencode real specialized
   subagents (architect, renderer, vulkan, testing, reviewer, docs, etc.)
   with scoped permissions, mirroring the roles described in `AGENTS.md`
   Section 10. These files are convenience wiring on top of layer 1, not a
   replacement — every opencode agent's prompt tells it to read the
   tool-agnostic docs first.

When using CLion/another tool, the human (or that tool's agent) reads
`AGENTS.md` + the `.specify/` tree directly; no opencode-specific
functionality is required to understand or continue the project.

## Consequences

- No vendor lock-in for the project's memory/process.
- Slight duplication of "agent roles" between `AGENTS.md` prose and
  `.opencode/agent/*.md` frontmatter — acceptable and intentional per this
  ADR; if they drift, `AGENTS.md` is the owning source (per the
  constitution's document-ownership rule), and `.opencode/agent/*` files
  must be corrected to match.

## Rejected alternatives

Building the entire process around opencode-specific mechanisms only
(rejected: user explicitly plans to also work in CLion by hand and
possibly with other AI tools).

## Future reconsideration criteria

Revisit if opencode gains/loses relevance in the user's workflow, or if
maintaining two layers proves to create real (not just theoretical) drift.
