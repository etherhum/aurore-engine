---
name: live-editor-check
description: Run the real Aurore editor on a temporary copy of projects/Sandbox and collect its log to prove a GPU/UI acceptance scenario (KI-0001). Use when a task needs a live editor/GPU check, "lancer l'editeur", or Vulkan validation evidence.
---

# Live editor check (Aurore)

CI has no GPU (KI-0001), so GPU/UI acceptance needs a live run. Never run the
editor on `projects/Sandbox` itself: imports and `imgui.ini` write into the
project and the working directory.

1. Build: `cmake --build --preset msvc-debug` (configure first if needed).
2. Copy the project and run from the scratch directory, log to a file:

```powershell
$tmp = Join-Path $env:TEMP ("aurore-live-" + (Get-Date -Format yyyyMMdd-HHmmss))
Copy-Item -Recurse projects/Sandbox "$tmp/Sandbox"
$exe = (Resolve-Path build/msvc-debug/editor/aurore_editor.exe).Path
Push-Location $tmp
& $exe --project "$tmp/Sandbox" *> "$tmp/editor.log"
Pop-Location
```

   The editor creates its device with validation enabled (`editor/main.cpp`).
   Run it in the background when you need to keep working, and ask the human
   to perform the interactive steps if you cannot drive the window reliably.
3. Inspect the log: `Select-String -Path "$tmp/editor.log" -Pattern 'VUID|Validation|error|warn'`.
   Any validation message is a failure (never suppress it, AGENTS.md 9).
4. Record evidence in the task ledger: revision, command, scenario performed,
   observed result, log excerpt. A build or a screenshot alone is not proof.
5. Leave the temp directory for the human unless they ask to delete it.
