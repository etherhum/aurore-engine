# Tasks: 0050 - Simplified plants for distance and shadows

Milestone: M51
Feature-ID: F5001
Status: APPROVED

## Shared task contract

- Read: the [spec and decisions](spec.md), [plan](plan.md), [research](research.md) and [ADR-0053](../../../docs/decisions/ADR-0053-plant-levels-of-detail.md) apply throughout.
- M, MG, G and P refer to [validation](plan.md#validation). Keep each evidence line under 800 characters.

## Atomic tasks

- [ ] T001 — Make simplified versions of a plant.
  Weight: heavy
  Host: mac
  Depends on: none
  Requirements: spec.md R1, R2; D1
  Scope: meshoptimizer in the manifest. The versions of a mesh part in `assets`: surface simplification, fewer and larger leaves, an error in metres, the version table of MeshData, tests. No drawing and no cache.
  Read: engine/assets/include/aurore/assets/mesh_data.hpp, engine/assets/include/aurore/assets/gltf_mesh_importer.hpp, vcpkg.json, ADR-0002.
  Acceptance: The five plant models of the Sandbox get versions near 1/4, 1/16 and 1/64 of their triangles, or a stated reason to stop. The area of the foliage stays within 10%. The same input gives the same bytes. An image shows each version beside the original at its distance. The time in Release and Debug is recorded.
  Validation: M with -L assets, P.

- [ ] T002 — Load the versions in the background and cache them.
  Weight: heavy
  Host: mac
  Depends on: T001
  Requirements: spec.md R1, R6; D2
  Scope: The cache file and its folder on both hosts, generation on a worker for the meshes that plants use, the versions in the buffers and the budget of the residency manager. Nothing in the project's files.
  Read: engine/residency/src/residency_manager.cpp (mesh path), engine/residency/src/mesh_upload.cpp, editor/user_settings.cpp, ADR-0045 Decision 4.
  Acceptance: The second opening computes nothing. A missing, short, damaged or outdated file is made again without an error for the user. Two editors at once do not damage a file. The scene opens as fast as before and the original draws until the versions are ready.
  Validation: M with -L residency, then the editor opened twice; macos-asan for the worker path; P.

- [ ] T003 — Draw each plant with the version it needs.
  Weight: heavy
  Host: mac
  Depends on: T002
  Requirements: spec.md R2, R3, R4; D3
  Scope: The choice of a version per plant and view in the culling shader and its C++ twin, the indirect draws of each version, the dithered cross-fade, the limits in VegetationQuality. No change of the RHI interface.
  Read: engine/scene_renderer/src/features/vegetation_feature.cpp, engine/scene_renderer/include/aurore/scene_renderer/vegetation_logic.hpp, shaders/vegetation_cull.comp.slang, shaders/layouts/vegetation.slang, shaders/shadow_alpha.vert.slang, plan.md "Design".
  Acceptance: The C++ twin and the shader choose the same version in the tests. Picking and the wind work on every version. A camera that moves away and back shows no jump in the plants or their shadows. 50,000 plants stay under the memory cap. Clean API and shader validation. The six scenes without plants change no pixel.
  Validation: M with -L scene_renderer, MG, one short editor session that the human watches, P.

- [ ] T004 — Set the limits for 120 frames per second.
  Weight: light
  Host: mac
  Depends on: T003
  Requirements: spec.md R5, R7
  Scope: The limits of each quality level, from the frame times and the image. The vegetation rows of docs/performance/mac-frame-times.md. New Mac references of the three scenes after the human approves their image.
  Read: docs/performance/mac-frame-times.md, engine/scene_renderer/src/quality.cpp, tests/golden/suite.json, KI-0029.
  Acceptance: The three scenes meet R5, or the miss is named with its cost. The human accepts the image against the old one, side by side and in motion.
  Validation: One series of the three scenes in Release, MG, P.

- [ ] T005 — Prove it on Windows and renew the references.
  Weight: light
  Host: windows
  Depends on: T004, 0049:T011
  Requirements: spec.md R7
  Scope: The nine cases and one live session on the RX 7900 XTX, new Windows references of the three scenes, their FLIP values against the Mac set, the frame times before and after. Fixes for what M51 broke.
  Read: .agents/procedures/live-editor-check.md, tests/golden/suite.json, plan.md "Order".
  Acceptance: The six other scenes change no pixel. The human approves the three new images. The Mac set passes the FLIP limit against the new Windows set.
  Validation: G, P.

- [ ] T006 — Converge M51.
  Weight: light
  Host: mac
  Depends on: T005
  Requirements: spec.md R1 to R7
  Scope: Code versus spec, plan, ADR and tasks. The architecture page, code map, features, known issues and debt where the milestone made them false. Run the demo.
  Read: spec.md, plan.md, ADR-0053, docs/architecture/overview.md.
  Acceptance: Every requirement has evidence, and the human demo of plan.md runs from its commands.
  Validation: MG on the final code, the full CI matrix, P.
