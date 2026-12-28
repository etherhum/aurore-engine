# Research: 0054 - Skeletal animation

2026-12-28, read on `3ddeda05`. No file of a candidate was downloaded: contents come from the publishers' pages and from the JSON headers of public copies, read over the network.

## What the engine has

- **Import:** `gltf_mesh_importer.cpp` refuses any file with a skin, an animation or morph targets. It reads every primitive, normals, one UV set and the node tree, and ignores materials. Each node becomes an entity, so a character would bring one entity per bone.
- **Drawing:** a `Draw` names a position buffer (12 bytes per vertex), an attribute buffer (36) and an index buffer. The scene pass, the cascades, the map from above and the entity ids all draw from them. Buffers with the same layout, written by a compute pass, need no change there. The grass and the plants already draw what compute passes wrote.
- **Culling** uses the bounds of the sub-mesh, that is of the rest pose.
- **Map from above:** it is drawn again when a buffer or a matrix of its content changes. A new pose in the same buffer would go unseen.
- **Character:** one `walk_speed`, 5 m/s in every scene. On the ground the velocity takes its new value in one tick. The only actions are `move`, `look` and `jump`, and the platform layer has no Shift key and one gamepad button.
- **Play:** 60 ticks per second. The display blends the last two ticks (ADR-0030). Stop puts the authored scene object back.
- **Golden cases** hold commands for frame 0 only. Scenarios can already hold input per frame.
- **The grey boxes** are in seven scenes. `character_course.json` has no body.

## Rules of glTF 2.0

[Specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html), sections on skins and animations:

- The transform of the node that holds the skinned mesh is ignored. Only the joints move it.
- Up to four joints per vertex in `JOINTS_0` and `WEIGHTS_0`; more come in further sets.
- Samplers are `LINEAR` (spherical for rotations), `STEP` or `CUBICSPLINE`.

## How others do it

- **Unreal** moves the vertices in a compute pass and keeps them in vertex buffers for all passes ([Skin Cache](https://dev.epicgames.com/documentation/en-us/unreal-engine/skeletal-mesh-rendering-paths-in-unreal-engine)). Its older path works in the vertex stage of each pass. Khronos teaches the compute form too ([Vulkan tutorial](https://docs.vulkan.org/tutorial/latest/Advanced_glTF/Skeletal_Compute_Skinning/01_introduction.html)).
- **Blending by speed:** ozz-animation blends walk, jog and run by one speed and adapts their playback so that the cycles stay in step ([sample](https://guillaumeblanc.github.io/ozz-animation/samples/blend/)). Unreal does it with [sync groups](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-sync-groups-in-unreal-engine). [Animancer](https://kybernetik.com.au/animancer/docs/manual/blending/mixers/synchronization) warns that an idle must not be in step with a walk.
- **Sliding:** a clip made on the spot has a speed at which its feet stand still: the speed at which a foot on the ground moves back. Played at real speed divided by that speed, the foot stays in place.

## Bounds

Each joint keeps the box of the vertices it moves, in its own space. A moved vertex is a weighted mean of its position under each of its joints, and each of those lies in that joint's moved box. So the box around all moved boxes always contains the surface. It is a little too large, never too small.

## Libraries

- **ozz-animation:** MIT, maintained (last push 2026-08-01), but without a port in vcpkg. It has its own file formats, made by offline tools from glTF.
- **Our own code:** key search, interpolation, a weighted mean of poses, matrices. A few hundred lines without a dependency.

## Characters

The human chose the first row on 2026-12-28 (D1). The version downloaded that day (3.0) differs from the copy measured below: 65 joints, 43 clips and a glTF of 7.6 MB. The clips the milestone needs are all in it.

| Candidate | Licence | Facts | Use |
| --- | --- | --- | --- |
| [Universal Animation Library](https://quaternius.itch.io/universal-animation-library), Quaternius | CC0 1.0 | Mannequin 1.83 m high, 13,743 triangles, 53 joints, two plain materials, no texture. 46 clips, among them `Idle_Loop`, `Walk_Loop`, `Jog_Fwd_Loop`, `Sprint_Loop`, `Jump_Start`, `Jump_Loop`, `Jump_Land`. The free set is a zip of 15 MB; the glTF in it was 4 MB in 2025. | **Chosen** |
| [Universal Base Characters](https://quaternius.itch.io/universal-base-characters), Quaternius | CC0 1.0 | Textured humans, some 13,000 triangles, no clips. Made for the library above; the free set is a zip of 122 MB. Not checked: whether the clips fit without retargeting. | Later, or D1 (b) |
| [KayKit Adventurers](https://github.com/KayKit-Game-Assets/KayKit-Character-Pack-Adventures-1.0) 1.0 | CC0 1.0 | One file of 3.6 MB per character with all clips, 41 joints. Cartoon figure with a large head, 2.25 m high beside our capsule of 1.8 m. | D1 (c) |
| [RobotExpressive](https://github.com/mrdoob/three.js/tree/dev/examples/models/gltf/RobotExpressive) | CC0 1.0 | Has morph targets and parts that hang on bones without weights. | No |
| [CesiumMan](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/CesiumMan) | CC BY 4.0, with a trademark | One walk only. | No |
| [Fox](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/Fox) | CC0 model, CC BY 4.0 rig and clips | An animal. | No |
| [Microsoft Rocketbox](https://github.com/microsoft/Microsoft-Rocketbox) | MIT | 115 real-looking people, FBX only, a repository of 4 GB. | No, needs conversion |
| Mixamo | Adobe's terms | Use in a game is free, but forum answers that cite Adobe's [FAQ](https://community.adobe.com/t5/mixamo-discussions/mixamo-faq-licensing-royalties-ownership-eula-and-tos/td-p/13234775) exclude giving away the raw files. The FAQ itself was not read. | No |

- The numbers of the first row come from a [public copy](https://github.com/J-Ponzo/gltf-universal-animation-library) of June 2025. The publisher is now at version 3.0 (2026-06-16), with a set without root motion. T001 checks the file it commits.
- The clips use `LINEAR` and `STEP` only, and the file requires no extension.

## Risks

- **The clips' own speeds are unknown** until the file is here. If the jog is far from 5 m/s, the scenes that get the character take a running speed that suits the clip.
- **The jump clip starts with a crouch**, but the controller leaves the ground at once. The clip must start at its take-off.
- **Metal repeats** the vegetation scenes only within a limit (KI-0029), and `particle_scene.json` has trees. A case in the character course, without plants, should repeat exactly.

## On Windows (T009)

2026-12-28, RX 7900 XTX, Windows 11, `msvc-release`, 1920x1080, High, in Play. Median GPU time of a frame in ms over 301 frames, with the mannequin and without its two meshes, two runs each.
A temporary patch logged the times and presented without waiting for the display. The GPU clock was not fixed.

| Scene | With | Without |
| --- | --- | --- |
| `particle_scene.json`, at rest | 3.16, 3.17 | 3.14, 3.19 |
| `particle_scene.json`, walking and running | 3.17, 3.15 | 3.14, 3.11 |
| `character_course.json`, walking and running | 0.264, 0.263 | 0.260, 0.259 |

- **The character** costs 0.04 ms at most, about as much as two runs differ in the forest. Its compute pass takes 0.003 to 0.004 ms.
- The Mac's times are in [mac-frame-times.md](../../../docs/performance/mac-frame-times.md#the-animated-character).
- **Worst FLIP tile** of the Windows images against the Mac set (limit 0.075): `character_idle` 0.059, `character_jump` 0.028, `character_walk` 0.027, `character_run` 0.221. The last one is [KI-0032](../../../docs/known-issues.md): the physics of the two hosts puts the character about 1 mm apart.
