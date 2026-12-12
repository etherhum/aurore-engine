# Objective record template

`/objective` (ADR-0039 Decision 6) copies this section into the first new
feature's `spec.md`. It is the single record of the human's objective, the one
decision batch and the bundle registered from it. Keep lines short; link to
`research.md` and the ADRs instead of repeating them.

```markdown
## Objective and decision batch

- **Objective (human, verbatim, YYYY-MM-DD):** "<the human's words>"
- **Restated:** <one sentence: what is true when the objective is met>
- **Research:** [research.md](research.md); planner slices: <list>
- **Out of scope:** <what this objective does not cover>

### Decisions

| ID | Question | Options | Recommendation | Answer (verbatim, date) |
|---|---|---|---|---|
| D1 | <question> | (a) ...; (b) ... | (a), because ... | "<answer>", YYYY-MM-DD |

### Bundle

- **ADRs:** <ADR-NNNN (ACCEPTED YYYY-MM-DD)>
- **Milestones:** <MNN title: features, exit criteria, human demo>
- **Features:** <NNNN-slug (F-ID)>, in execution order
- **First task for `/next`:** <NNNN:T000>
- **Still needs the human:** <GPU/UI checks, demos, later approvals>

### Execution rule

`/next` executes this bundle without further gates. It stops and asks on a
material change to a decision above, a destructive or irreversible action, a new
dependency or public format change outside the batch, a GPU/UI check that needs
the human, or two failed diagnosis-and-fix cycles.
```
