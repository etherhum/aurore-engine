# Aurore Engine

Aurore is a game engine written from scratch in C++23, with its own renderer and editor. It runs on Vulkan on Windows and on Metal on a Mac.
It is a long-term personal project, developed with heavy AI assistance under a written engineering process.

![A tree on a grassy hill, rendered by Aurore](docs/images/foliage.jpg)

| | |
|---|---|
| ![Courtyard scene lit by an HDR environment](docs/images/courtyard.jpg) | ![The same courtyard in volumetric fog with two point lights](docs/images/fog.jpg) |
| ![Procedural grass around the player character](docs/images/grass.jpg) | ![Terrain with layered dirt, grass and rock](docs/images/terrain.jpg) |

These are reference images from the engine's own regression suite (`tests/golden/`), captured in the editor.

![The editor: hierarchy, lit view with its tools, inspector and assets](docs/images/editor.jpg)

## What works today

**Rendering**
- Physically based materials, HDR image-based lighting, clustered point lights and spotlights, and shadows from the sun (four cascades) and from up to four spotlights
- Physical sky with aerial perspective, driven by the sun's position and real light units
- A time of day that moves the sun in Play, with a moon and stars at night, and an exposure that adapts to the image
- Volumetric fog with light shafts and the beams of spotlights, computed in a camera-aligned volume
- Volumetric clouds in two layers and thin high ones, which the camera can enter: they shade the ground, light the scene and follow a weather that changes over time
- Particles moved by the GPU: dust, pollen and falling leaves in the wind, rain with splashes and wet ground, and snow. Roofs and trees keep them off
- Terrain with level of detail, painted material layers, and sculpting in the editor
- Vegetation culled and drawn by the GPU, with procedural grass, wind and automatic simplified versions of plants
- A render graph that places every barrier, shares transient memory and uses async compute
- Shaders written in Slang, with hot reload in Debug builds

**Engine**
- Backend-neutral rendering interface, implemented on Vulkan and on Metal 4
- Sparse-set ECS, versioned JSON scenes and persistent asset identifiers
- Jolt physics, a character controller, a follow camera and an input action system
- Skinned characters that idle, walk, run, jump and fall
- Job system and budgeted streaming of assets to the GPU

**Editor**
- An interface with its own widgets and style: scene hierarchy, inspector, asset browser with glTF import, log
- Move, rotate and scale tools with snapping, for one or several entities, with undo and redo
- A command palette, keyboard shortcuts, and a question before unsaved work is lost
- Play and Stop inside the editor
- Scriptable from the command line and through an MCP server, with replayable scenarios and image comparisons

Audio is not implemented yet. The [roadmap](ROADMAP.md) shows what comes next.

## Platforms

| Platform | State |
|---|---|
| Windows 11 x64, Vulkan | Main platform: engine, editor, tests |
| macOS on Apple Silicon | Second platform: the engine modules, the editor, the shader tools and the `aurore` tool build and pass their tests. The Metal backend passes the same GPU tests as Vulkan, and the editor opens and plays the sample scenes. The reference scenes are compared with Windows |

## Build and run on Windows

You need Visual Studio 2026 with the C++ workload, LLVM, CMake, Ninja, PowerShell 7, vcpkg, Git LFS and the Vulkan SDK.
The [Windows guide](docs/setup/windows.md) covers each step, and [toolchain.md](docs/setup/toolchain.md) lists the exact versions.

```powershell
git lfs install
git lfs pull
./scripts/dev.ps1 configure
./scripts/dev.ps1 build
./scripts/dev.ps1 test
```

Open the editor on a temporary copy of the sample project:

```powershell
./scripts/dev.ps1 editor -Scene Assets/Scenes/vegetation_scene.json
```

Other scenes to try are `starter_scene.json`, `fog_scene.json`, `sky_scene.json`, `terrain_scene.json`, `cloud_scene.json` and `particle_scene.json`, whose weather changes in Play, and `day_scene.json`, where a day passes in two minutes.
On an Apple Silicon Mac, follow the [macOS guide](docs/setup/macos.md). `scripts/dev.sh editor` opens the editor there.

## Repository layout

| Path | Content |
|---|---|
| `engine/` | Engine modules, one static library each ([code map](docs/architecture/code-map.md)) |
| `editor/` | The editor application |
| `shaders/` | Slang shaders and shared data layouts |
| `projects/Sandbox/` | Sample project with its scenes and assets |
| `samples/` | Small programs that exercise one subsystem |
| `tests/` | More than 1,500 Catch2 test cases and the reference images |
| `tools/`, `scripts/` | Command line tools, build and quality scripts |
| `docs/` | [Architecture](docs/architecture/overview.md), [design decisions](docs/decisions/), setup guides |

## How it is built

Most of the code is written by AI agents. A human sets the goals and approves the architecture.
The repository keeps the whole process in the open:

- Every significant technical choice has a [decision record](docs/decisions/) with the options that were rejected.
- Each feature has a specification, a plan and a task ledger with its evidence in `.specify/specs/`.
- [AGENTS.md](AGENTS.md) and the [constitution](.specify/memory/constitution.md) hold the rules that the agents follow.
- [PROJECT_STATUS.md](PROJECT_STATUS.md) and [MILESTONES.md](MILESTONES.md) track the current state, and [FEATURES.md](FEATURES.md) lists every feature.

Agents resume work with the [one-task protocol](.agents/protocols/next.md).

The public history has one commit per milestone. Ledgers and older documents cite pull requests, commits and CI runs
of the private repository where the work took place, so those references do not resolve here
([ADR-0049](docs/decisions/ADR-0049-public-release.md)).

## License

The code is under the [MIT License](LICENSE). The sample assets come from Poly Haven, ambientCG and Khronos under CC0,
and their sources are listed in the [asset notes](projects/Sandbox/Assets/README.md).
The editor's fonts are Inter (SIL Open Font License) and Lucide (ISC).
Dependencies keep their own licenses ([notices](docs/setup/third-party-notices.md)).
