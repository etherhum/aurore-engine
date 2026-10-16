# Shared sample assets

Files here are copied next to the sample executables (`lighting_demo`, `pbr_demo`,
`textured_mesh_demo`) by their CMake `POST_BUILD` steps; `textures/debug_uv.png` is the only
file they use (its provenance was never recorded in this README - a pre-existing gap, not
changed by this move). Do not add a new asset without recording its license here.

`sphere.glb` and its identity sidecar `sphere.glb.meta.json` moved on 2026-10-15 (0020:T001)
into the editor's default project: see
[`projects/Sandbox/Assets/README.md`](../projects/Sandbox/Assets/README.md) for the license
record and the sidecar rules (the sidecar is persistent reference data, not disposable build
output). The `AssetId` is unchanged.

## glTF test fixtures

The glTF fixtures under [`tests/fixtures/gltf/`](../tests/fixtures/gltf/README.md) (0020:T002)
are authored by this project for its importer tests (hand-computed single-triangle/quad
geometry, no third-party content) and are dedicated to the public domain under
[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/legalcode). They live outside any
project's `Assets/`, so they have no identity sidecars.

See [ADR-0011](../docs/decisions/ADR-0011-asset-identity.md),
[ADR-0019](../docs/decisions/ADR-0019-project-assets-static-import.md) and
[KI-0010](../docs/known-issues.md#ki-0010--mesh-reference-resolution-is-session-scoped).
