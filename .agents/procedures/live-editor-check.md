# Live editor check (Aurore)

CI has no GPU (KI-0001), so GPU/UI acceptance needs a live run. Never run the
editor on `projects/Sandbox` itself: imports and `imgui.ini` write into the
project and the working directory.

1. Build: `./scripts/dev.ps1 build` (it enters the developer environment itself).
2. Run the editor on a fresh temp copy of the project, logging to a file:

```powershell
./scripts/dev.ps1 editor                                   # waits, then reports exit code and problems
./scripts/dev.ps1 editor -Scene Assets/Scenes/sky_scene.json -Detach   # returns work=, log=, pid=
```

   The editor creates its device with validation enabled (`editor/editor_app.cpp`).
   `--scene` opens a scene instead of the demo scene (a scene that cannot be loaded
   exits with code 1); `--log-file` writes every log line to `<work>/editor.log`.
   An agent that cannot drive the window (no computer use) leaves the interactive
   steps to the human and keeps the evidence pending until they are done.
3. Inspect the log: `Select-String -Path "<work>/editor.log" -Pattern 'VUID|Validation|error|warn'`.
   Any validation message is a failure (never suppress it, AGENTS.md 9).
4. Record evidence in the task ledger: revision, command, scenario performed,
   observed result, log excerpt. A build or a screenshot alone is not proof.
5. Leave the temp directory for the human unless they ask to delete it.
