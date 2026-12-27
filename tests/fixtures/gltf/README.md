# glTF importer fixtures

Authored by the Aurore project for the importer tests (spec 0020 T002, ADR-0019 section 7);
no third-party content. Dedicated to the public domain under
[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/legalcode). All geometry is a few
vertices whose positions, normals, UVs and indices are hand-computable; the expected values are
written in `tests/test_gltf_import.cpp`, not derived from the importer.

They sit outside any project's `Assets/` and have no `.meta.json` sidecars. Tests copy a fixture
into a temporary directory before importing it (project imports write a
sidecar beside the source).

| File | Content |
|---|---|
| `triangle.glb` | Self-contained GLB: one node `Tri`, one triangle with NORMAL, TEXCOORD_0 and u16 indices |
| `triangle_external.gltf` + `.bin` | The same triangle with an external buffer |
| `nested_nodes.gltf` | Two scenes (the default is scene 1): `Root` (translation) with `Arm` (rotation + scale), `Hand` (a `matrix`) and `Mirror` (negative X scale); `Unused` only in scene 0 |
| `instanced.gltf` | One mesh instanced by nodes `A` and `B` |
| `two_primitives.gltf` | One mesh with a triangle primitive and a quad primitive |
| `index_types.gltf` | Three meshes using u8, u16 and u32 indices |
| `non_indexed.gltf` | A non-indexed primitive (two triangles) with NORMAL and no TEXCOORD_0 |
| `flat_normals.gltf` | No NORMAL: an indexed two-triangle roof and a degenerate triangle |
| `normalized_uv.gltf` | Normalized u8 (with `byteStride` 4) and normalized u16 TEXCOORD_0 |
| `meshes_only.gltf` | A mesh and no nodes or scenes |
| `warnings.gltf` | A camera, `KHR_lights_punctual` (not required), a material, texture and image, an empty node: imports with warnings |
| `matrix_reflection.gltf` | A node whose `matrix` is a rotation with a reflection and a translation |
| `reject_*.gltf` | One refusal each: `skin` (a skin and no weights), `animation` (without a skin), `morph_targets`, `sparse`, `required_extension`, `missing_buffer`, `malformed`, `line_primitive`, `no_geometry`, `index_out_of_range`, `partial_triangle` (4 indices), `position_format` (u16 POSITION), `normal_count_mismatch`, and malformed data: `accessor_out_of_bounds`, `view_offset_wraps` (a size_t-wrapping bufferView offset), `stride_smaller_than_element`, `bad_accessor_index`, `bad_index_accessor`, `node_reached_twice`, `node_cycle`, `bad_node_index`, `bad_mesh_index`, `bad_default_scene` |
