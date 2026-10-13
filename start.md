> **Historical originating brief — reference only (classified 2026-10-06).**
> This prompt preserves the initial project vision; its illustrative phase,
> ADR, setup, and workflow suggestions are not current instructions or approval.
> Follow [AGENTS.md](AGENTS.md), the [constitution](.specify/memory/constitution.md),
> [PROJECT_STATUS.md](PROJECT_STATUS.md), and the
> [current architecture map](docs/architecture/overview.md) for authoritative
> decisions and the next checkpoint. The original brief below is unchanged.

est-ce que tu peux analyser / est-ce que tu comprends ce prompt, dis moi ensuite si il est bien ou si je peux le completer ou autre pour commencer le projet, et ensuite dit moi si le prompt demande le meilleur workflow / un workflow car c'est ce que je recherche:



Je veux concevoir et développer un game engine moderne de très haut niveau, destiné à devenir un projet portfolio majeur et potentiellement un projet de plusieurs années.



Le nom de travail du moteur sera "Aurore Engine".



============================================================

1\. OBJECTIF GLOBAL

&#x20;  ============================================================



Je veux construire un moteur de jeu capable, à terme, de permettre de créer un jeu complet de A à Z, avec un niveau de rendu et une architecture inspirés des moteurs et technologies utilisés dans l'industrie AAA :



\- Unreal Engine

\- moteurs propriétaires de Rockstar

\- moteurs propriétaires de Naughty Dog

\- moteurs propriétaires d'autres studios AAA

\- technologies modernes de recherche graphics / rendering



L'objectif n'est PAS simplement de faire un petit moteur pédagogique.



Je veux aller aussi loin que techniquement possible, avec comme ambition :



\- rendu AAA

\- architecture moteur professionnelle

\- outils professionnels

\- editor complet

\- pipeline d'assets complet

\- runtime complet

\- gameplay framework

\- systèmes physiques

\- animation

\- audio

\- AI

\- VFX

\- rendering moderne

\- ray tracing

\- GPU-driven rendering

\- outils de profiling/debugging

\- tests très complets

\- CI/CD

\- documentation technique

\- benchmarks



Je veux également laisser de la place à la recherche et à l'innovation.



Si une technique permet potentiellement de dépasser certaines approches existantes, elle peut être étudiée et implémentée expérimentalement.



Cependant :



NE PAS chercher l'innovation artificiellement.



Une technologie doit être introduite parce qu'elle apporte une amélioration réelle ou constitue une expérimentation technique pertinente.



Le projet peut durer plusieurs années.



La priorité absolue est :



1\. qualité architecturale

2\. qualité du code

3\. maintenabilité

4\. correctness

5\. tests

6\. performance

7\. évolutivité

8\. qualité du rendering

9\. fonctionnalités

10\. vitesse de développement



Ne jamais sacrifier l'architecture pour avancer rapidement.



============================================================

2\. LANGAGE ET PLATEFORME

&#x20;  ============================================================



Langage :



\- C++23



Plateforme initiale :



\- Windows 11



Architecture portable dès le départ.



Les autres plateformes ne sont PAS nécessaires immédiatement.



Cependant, éviter les choix qui rendraient impossible ou extrêmement coûteux :



\- Linux

\- macOS

\- autres plateformes

\- consoles

\- autres APIs graphiques



dans le futur.



============================================================

3\. RENDERER

&#x20;  ============================================================



Je veux une abstraction permettant plusieurs backends graphiques.



Architecture conceptuelle :



Engine

  ↓

Renderer

  ↓

RHI / Graphics Abstraction

  ↓

Backend

  ├── Vulkan

  ├── DirectX 12

  └── éventuellement autres APIs dans le futur



Premier backend :



Vulkan.



L'architecture du moteur ne doit PAS être couplée directement à Vulkan.



Le backend Vulkan doit être isolé.



============================================================

4\. RENDERING AMBITION

&#x20;  ============================================================



Je veux viser le meilleur rendu possible avec les technologies pertinentes.



Étudier et intégrer lorsque pertinent :



\- Vulkan moderne

\- ray tracing

\- ray-traced shadows

\- ray-traced reflections

\- ray-traced ambient occlusion

\- ray-traced global illumination

\- path tracing

\- hybrid rasterization + ray tracing

\- PBR

\- HDR

\- physically based lighting

\- global illumination

\- advanced shadows

\- cascaded shadows

\- virtualized shadow techniques

\- volumetric rendering

\- volumetric fog

\- clustered lighting

\- tiled lighting

\- deferred rendering

\- forward+

\- GPU-driven rendering

\- indirect rendering

\- mesh shaders

\- compute shaders

\- bindless resources

\- descriptor indexing

\- virtual texturing

\- texture streaming

\- geometry streaming

\- temporal anti-aliasing

\- temporal reconstruction

\- temporal upscaling

\- DLSS

\- FSR

\- XeSS

\- motion vectors

\- temporal reprojection

\- GPU particles

\- terrain

\- foliage

\- water

\- procedural generation

\- advanced post-processing

\- virtualized geometry

\- modern GI techniques

\- denoising

\- reconstruction

\- physically based atmosphere/sky

\- advanced image-based lighting



Toute technologie moderne pertinente découverte pendant la recherche doit être évaluée.



Le renderer doit être scalable.



Exemple :



Ultra

High

Medium

Low

Custom



avec des paramètres indépendants.



L'utilisateur doit pouvoir désactiver les systèmes coûteux.



============================================================

5\. HARDWARE DE DEVELOPPEMENT

&#x20;  ============================================================



Machine principale :



AMD Radeon RX 7900 XTX

24 GB VRAM



Le moteur doit pouvoir exploiter fortement ce GPU.



Cependant, il doit rester scalable sur des GPU moins puissants.



Ne jamais concevoir le moteur uniquement autour de cette carte.



============================================================

6\. ARCHITECTURE ENGINE

&#x20;  ============================================================



Je veux une architecture inspirée des pratiques industrielles modernes des moteurs AAA.



Ne pas copier aveuglément Unreal Engine.



Analyser les principes communs aux moteurs modernes :



\- modularité

\- data-oriented design

\- ECS

\- object/component architecture

\- hybrid architecture

\- memory systems

\- custom allocators

\- job systems

\- task graphs

\- multithreading

\- resource lifetime management

\- handles

\- reflection

\- serialization

\- scene systems

\- asset systems

\- streaming

\- hot reload

\- plugins

\- module boundaries



Choisir une architecture adaptée à Aether.



Si une architecture hybride ECS + object/component system est préférable, l'utiliser.



Le choix doit être justifié.



============================================================

7\. ECS

&#x20;  ============================================================



Étudier :



\- pure ECS

\- archetype ECS

\- sparse-set ECS

\- hybrid ECS

\- object/component + ECS



Choisir l'approche la plus pertinente.



Priorités :



\- performance

\- cache locality

\- ergonomics

\- multithreading

\- tooling

\- editor integration

\- serialization

\- debugging

\- scalability



============================================================

8\. MEMORY

&#x20;  ============================================================



Étudier et implémenter progressivement :



\- memory tracking

\- custom allocators

\- arenas

\- pools

\- frame allocators

\- scratch allocators

\- object pools

\- GPU memory allocation

\- resource lifetime

\- allocation diagnostics

\- leak detection



Ne pas construire inutilement un système complexe avant d'en avoir besoin.



Mais l'architecture doit permettre son évolution.



============================================================

9\. THREADING / JOB SYSTEM

&#x20;  ============================================================



Le moteur doit être conçu pour exploiter les CPU modernes.



Étudier :



\- worker thread pools

\- jobs

\- task graph

\- dependency graph

\- work stealing

\- fibers si pertinent

\- async asset loading

\- parallel ECS systems

\- parallel rendering preparation



Le choix doit être justifié.



============================================================

10\. RENDERER ARCHITECTURE

&#x20;   ============================================================



Le renderer doit être conçu comme un véritable renderer moderne.



Étudier notamment :



\- RHI

\- GPU resource manager

\- buffer manager

\- texture manager

\- descriptor system

\- bindless

\- shader system

\- pipeline system

\- material system

\- frame graph

\- render graph

\- GPU scene

\- render passes

\- synchronization

\- barriers

\- resource lifetime

\- command submission

\- async compute

\- GPU-driven rendering



Le Render Graph / Frame Graph doit être étudié sérieusement.



Le code Vulkan ne doit pas être dispersé dans les systèmes gameplay.



============================================================

11\. SHADERS

&#x20;   ============================================================



Étudier le meilleur choix moderne pour le système shader.



Comparer notamment les technologies pertinentes en 2026.



Le shader pipeline doit permettre :



\- compilation

\- caching

\- reflection

\- permutations

\- hot reload

\- validation

\- debug

\- shader dependency tracking



Ne pas choisir un langage de shader uniquement parce qu'il est populaire.



Justifier le choix.



============================================================

12\. PHYSICS

&#x20;   ============================================================



Je ne veux pas nécessairement réimplémenter toute la physique.



Créer une abstraction :



Physics Interface

    ↓

Physics Backend



Évaluer :



\- PhysX

\- Jolt

\- autres solutions pertinentes



Critères :



\- performances

\- maturité

\- licence

\- fonctionnalités

\- intégration C++

\- adoption

\- maintenabilité

\- debug tooling



L'architecture doit permettre de remplacer le backend.



============================================================

13\. ANIMATION

&#x20;   ============================================================



Je veux une architecture moderne.



Étudier :



\- skeletal animation

\- animation blending

\- state machines

\- animation graphs

\- IK

\- procedural animation

\- root motion

\- ragdolls

\- animation compression

\- animation streaming

\- motion matching

\- facial animation

\- pose systems



Le choix doit être justifié.



============================================================

14\. AI

&#x20;   ============================================================



Architecture permettant :



\- navigation

\- navmesh

\- pathfinding

\- behavior trees

\- perception

\- utility AI

\- GOAP si pertinent

\- crowd simulation

\- gameplay AI



Commencer raisonnablement et faire évoluer le système.



============================================================

15\. AUDIO

&#x20;   ============================================================



Créer une abstraction audio.



Étudier les solutions existantes pertinentes.



Prévoir :



\- 3D spatial audio

\- mixing

\- DSP

\- effects

\- reverb

\- occlusion

\- streaming

\- audio assets



Ne pas réinventer inutilement des systèmes industriels déjà excellents.



============================================================

16\. SCRIPTING

&#x20;   ============================================================



Commencer avec :



C++ gameplay.



Architecture permettant d'ajouter ultérieurement :



\- Lua

\- C#

\- autre langage pertinent

\- visual scripting



Ne pas introduire trop tôt un langage supplémentaire sans besoin réel.



============================================================

17\. EDITOR

&#x20;   ============================================================



Créer progressivement un véritable editor.



Fonctionnalités à terme :



\- scene editor

\- viewport

\- hierarchy

\- inspector

\- entity/component editing

\- transform gizmos

\- asset browser

\- material editor

\- shader editor

\- animation editor

\- particle/VFX editor

\- terrain editor

\- lighting tools

\- profiler

\- render debugger

\- console

\- log viewer

\- physics debugger

\- project settings

\- input editor

\- play mode

\- pause

\- step frame

\- hot reload

\- build

\- cook

\- package



L'editor doit être traité comme un produit à part entière avec une architecture propre.



============================================================

18\. ASSET PIPELINE

&#x20;   ============================================================



Créer un véritable pipeline :



Source Asset

    ↓

Importer

    ↓

Validation

    ↓

Dependency Graph

    ↓

Processed Asset

    ↓

Cooked Asset

    ↓

Runtime Asset



Prévoir :



\- Asset Database

\- UUID

\- dependency tracking

\- importers

\- validation

\- caching

\- cooking

\- streaming

\- hot reload

\- derived data cache

\- asset versioning



Formats à étudier :



\- glTF

\- FBX

\- OBJ

\- PNG

\- JPEG

\- HDR

\- EXR

\- WAV

\- OGG

\- autres formats pertinents



============================================================

19\. GAMEPLAY

&#x20;   ============================================================



Le moteur doit permettre de construire un jeu complet.



Prévoir progressivement :



\- input

\- gameplay framework

\- entities

\- components

\- cameras

\- physics

\- animation

\- audio

\- AI

\- UI

\- save/load

\- serialization

\- localization

\- VFX

\- particles

\- cinematics

\- scripting

\- scene management



Networking :



Aucun support nécessaire au départ.



Mais l'architecture ne doit pas rendre le multiplayer impossible.



============================================================

20\. TESTING

&#x20;   ============================================================



Je veux un niveau de testing extrêmement élevé.



Prévoir :



\- unit tests

\- integration tests

\- system tests

\- engine tests

\- rendering tests

\- GPU tests

\- asset tests

\- serialization tests

\- ECS tests

\- physics tests

\- animation tests

\- shader tests

\- performance tests

\- benchmark tests

\- regression tests

\- end-to-end tests

\- smoke tests

\- memory tests

\- multithreading tests

\- deterministic tests

\- golden image tests



Pour le renderer :



Scene

 ↓

Render

 ↓

Reference Image

 ↓

Comparison

 ↓

Pass / Fail



Les seuils de comparaison doivent être adaptés au type de test et documentés.



============================================================

21\. VULKAN VALIDATION

&#x20;   ============================================================



Utiliser au maximum :



\- Vulkan Validation Layers

\- synchronization validation

\- GPU-assisted validation lorsque pertinente

\- RenderDoc

\- AMD GPU tooling

\- NVIDIA tooling lorsque pertinent



Aucun warning Vulkan ne doit être ignoré sans justification.



Ne jamais désactiver une validation uniquement pour faire passer un test.



============================================================

22\. PERFORMANCE

&#x20;   ============================================================



Performance engineering permanente.



Prévoir :



\- CPU profiling

\- GPU profiling

\- frame timings

\- memory profiling

\- allocation profiling

\- cache analysis

\- threading analysis

\- GPU utilization

\- benchmark suite

\- regression detection



Utiliser notamment un profiler moderne comme Tracy si pertinent.



Toute optimisation significative doit idéalement avoir :



BEFORE

 ↓

benchmark/profile

 ↓

CHANGE

 ↓

benchmark/profile

 ↓

AFTER



Ne pas accepter "this should be faster" comme justification.



============================================================

23\. BUILD SYSTEM

&#x20;   ============================================================



Étudier et utiliser une stack professionnelle.



Candidats initiaux :



\- CMake

\- CMake Presets

\- Ninja

\- vcpkg manifest mode

\- MSVC

\- Clang/LLVM

\- clang-format

\- clang-tidy



Vérifier l'état actuel de ces outils avant de figer la stack.



============================================================

24\. CI/CD

&#x20;   ============================================================



GitHub + GitHub Actions initialement.



CI potentielle :



\- MSVC Debug

\- MSVC Release

\- Clang Release

\- unit tests

\- integration tests

\- static analysis

\- formatting

\- sanitizers

\- engine smoke tests

\- rendering regression tests

\- benchmarks lorsque pertinent



La CI doit devenir une barrière de qualité.



============================================================

25\. CODE QUALITY

&#x20;   ============================================================



Principes obligatoires :



\- RAII

\- ownership explicite

\- éviter les raw owning pointers

\- faible couplage

\- forte cohésion

\- interfaces propres

\- modules clairement séparés

\- pas de global mutable state inutile

\- warnings as errors

\- static analysis

\- sanitizers

\- tests

\- documentation

\- profiling

\- benchmarks

\- code review



Aucune dépendance externe ne doit être ajoutée sans justification.



============================================================

26\. DOCUMENTATION / PROJECT MEMORY

&#x20;   ============================================================



Le repository doit être auto-documenté.



Les agents doivent disposer d'une mémoire persistante.



Structure initiale envisagée :



AGENTS.md

PROJECT\_STATUS.md



.specify/

├── memory/

│   ├── constitution.md

│   ├── architecture.md

│   ├── renderer.md

│   ├── vulkan.md

│   ├── coding-standards.md

│   ├── testing.md

│   └── performance.md

│

├── specs/

└── templates/



.agents/

└── skills/



docs/

├── roadmap/

├── architecture/

├── rendering/

├── vulkan/

├── ecs/

├── editor/

├── asset-pipeline/

└── decisions/



============================================================

27\. DOCUMENT OWNERSHIP

&#x20;   ============================================================



Chaque information doit avoir une source de vérité.



Exemple :



constitution.md

→ règles fondamentales du projet



AGENTS.md

→ règles opérationnelles pour les agents



ROADMAP.md

→ direction globale du projet



MILESTONES.md

→ étapes majeures



FEATURES.md

→ catalogue global des fonctionnalités



PROJECT\_STATUS.md

→ état actuel



spec.md

→ exigences d'une feature



plan.md

→ architecture d'implémentation de cette feature



tasks.md

→ tâches concrètes



ADR

→ décisions architecturales



research.md

→ recherches ayant conduit aux choix techniques



Ne jamais dupliquer inutilement une information dans plusieurs fichiers.



Si deux documents se contredisent :



1\. détecter la contradiction

2\. ne pas choisir silencieusement

3\. identifier le document propriétaire

4\. corriger les documents concernés

5\. créer/modifier un ADR si nécessaire



============================================================

28\. DOCUMENT CONSULTATION RULE

&#x20;   ============================================================



AVANT TOUTE TÂCHE SIGNIFICATIVE :



L'agent DOIT consulter les documents pertinents.



Minimum :



1\. AGENTS.md

2\. constitution.md

3\. PROJECT\_STATUS.md

4\. ROADMAP.md / milestone actuelle

5\. spec de la feature

6\. plan

7\. tasks

8\. ADR concernés

9\. skills concernés



Ne pas supposer que la mémoire de la conversation suffit.



Le repository est la source de vérité.



============================================================

29\. DOCUMENT UPDATE RULE

&#x20;   ============================================================



APRÈS TOUT CHANGEMENT SIGNIFICATIF :



L'agent DOIT vérifier quels documents doivent être mis à jour.



Potentiellement :



\- PROJECT\_STATUS.md

\- FEATURES.md

\- ROADMAP.md

\- spec

\- plan

\- tasks

\- ADR

\- architecture docs

\- research docs

\- performance baselines

\- known issues

\- technical debt



Ne jamais laisser volontairement la documentation dans un état obsolète.



Si un document n'a pas besoin d'être modifié, c'est acceptable.



Mais l'agent doit avoir vérifié sa pertinence.



============================================================

30\. PROJECT ROADMAP

&#x20;   ============================================================



Le projet doit être développé progressivement.



Ne jamais demander :



"continue le moteur"



ou :



"implémente le prochain truc intéressant".



La prochaine tâche doit être déterminée par la roadmap et les dépendances.



Structure :



ROADMAP

 ↓

MILESTONE

 ↓

FEATURE

 ↓

SPEC

 ↓

PLAN

 ↓

TASKS

 ↓

IMPLEMENTATION

 ↓

TEST

 ↓

REVIEW

 ↓

CONVERGE

 ↓

DONE



============================================================

31\. ROADMAP

&#x20;   ============================================================



Créer une roadmap globale couvrant plusieurs années potentielles.



Elle doit être suffisamment détaillée pour représenter :



\- systèmes

\- dépendances

\- milestones

\- fonctionnalités

\- recherche

\- expérimentation



Mais elle ne doit PAS prétendre connaître précisément toutes les décisions techniques futures.



La roadmap est évolutive.



============================================================

32\. DEPENDENCY GRAPH

&#x20;   ============================================================



La roadmap doit être dependency-aware.



Exemple :



Platform

 ↓

Window

 ↓

Vulkan Context

 ↓

Device

 ↓

Resource System

 ↓

Shader System

 ↓

Pipeline System

 ↓

Render Graph

 ↓

Materials

 ↓

Lighting

 ↓

Advanced Rendering

 ↓

Ray Tracing



Une feature ne peut pas devenir "next" si ses dépendances ne sont pas satisfaites.



============================================================

33\. MILESTONES

&#x20;   ============================================================



Chaque milestone doit avoir :



\- objective

\- scope

\- dependencies

\- features

\- architecture

\- tests

\- benchmarks

\- exit criteria

\- Definition of Done

\- known risks



Une milestone n'est DONE que lorsque ses critères sont satisfaits.



============================================================

34\. FEATURES

&#x20;   ============================================================



Créer un catalogue global.



États :



\[ ] Planned

\[\~] In Progress

\[x] Implemented

\[!] Blocked

\[-] Deferred / Rejected



Les IDs de features doivent rester stables.



Ne jamais renommer arbitrairement un ID déjà référencé.



============================================================

35\. PROJECT\_STATUS

&#x20;   ============================================================



PROJECT\_STATUS.md doit rester court et immédiatement lisible.



Contenir :



\- current milestone

\- current feature

\- current task

\- completed milestones

\- blockers

\- known bugs

\- technical debt

\- active architectural decisions

\- performance baseline

\- next allowed tasks



============================================================

36\. SPEC OF SPECS

&#x20;   ============================================================



Le projet étant extrêmement large, ne pas essayer de créer une seule spec gigantesque.



Utiliser une approche "spec of specs".



La roadmap globale décompose le projet en sous-features.



Chaque sous-feature doit pouvoir avoir :



spec.md

plan.md

research.md

checklist.md

tasks.md



Chaque feature doit être suffisamment petite pour rester compréhensible par l'agent.



============================================================

37\. SPEC-DRIVEN DEVELOPMENT

&#x20;   ============================================================



Utiliser un workflow inspiré de Spec Kit :



constitution

 ↓

specify

 ↓

clarify

 ↓

plan

 ↓

checklist

 ↓

tasks

 ↓

analyze

 ↓

implement

 ↓

converge



Adapter les commandes à l'outil d'agent utilisé.



Pour les grosses features :



roadmap

 ↓

sub-spec

 ↓

specify

 ↓

plan

 ↓

tasks

 ↓

implement

 ↓

converge



============================================================

38\. TRACEABILITY

&#x20;   ============================================================



Toute feature importante doit être traçable :



Requirement

 ↓

Spec

 ↓

Design

 ↓

Task

 ↓

Code

 ↓

Test

 ↓

Validation



Lorsqu'une exigence n'est pas testable, identifier pourquoi.



Lorsqu'un morceau de code important n'est couvert par aucune exigence, évaluer s'il est nécessaire.



============================================================

39\. CHECKLISTS

&#x20;   ============================================================



Utiliser les checklists comme "tests des requirements".



Une checklist doit pouvoir vérifier :



\- requirements complets

\- architecture cohérente

\- edge cases

\- failure modes

\- performance

\- testing

\- documentation

\- observability

\- security lorsque pertinent



Une checklist n'est pas une simple todo-list.



============================================================

40\. IMPLEMENTATION TASKS

&#x20;   ============================================================



Les tâches doivent être petites, atomiques et dependency-ordered.



Éviter :



"Implement the entire rendering system."



Préférer :



"Implement VulkanBuffer abstraction."



puis :



"Add VulkanBuffer lifetime tracking."



puis :



"Add staging buffer upload."



puis :



"Add buffer tests."



etc.



Une tâche doit idéalement être :



\- compréhensible

\- testable

\- reviewable

\- revertable

\- limitée en scope



============================================================

41\. DEFINITION OF DONE

&#x20;   ============================================================



Une feature n'est PAS terminée parce qu'elle compile.



DONE signifie, lorsque pertinent :



\- implementation complete

\- architecture respected

\- tests added

\- tests passing

\- static analysis passing

\- formatting passing

\- sanitizers passing

\- Vulkan validation passing

\- benchmarks measured

\- performance baseline updated

\- documentation updated

\- ADR updated

\- no unexplained warnings

\- no critical bugs

\- spec satisfied

\- tasks completed

\- convergence successful

\- PROJECT\_STATUS updated

\- FEATURES updated



============================================================

42\. CONVERGENCE

&#x20;   ============================================================



Après implémentation, effectuer systématiquement une vérification :



Codebase

vs

Spec

vs

Plan

vs

Tasks



Identifier :



\- missing functionality

\- incomplete implementation

\- architecture drift

\- untested requirements

\- undocumented behavior

\- TODOs

\- regressions



Corriger les gaps.



Ne pas déclarer une feature DONE avant convergence.



============================================================

43\. ARCHITECTURAL DECISIONS

&#x20;   ============================================================



Toute décision importante doit être documentée dans un ADR.



Exemples :



ADR-0001-cpp-standard

ADR-0002-renderer-abstraction

ADR-0003-ecs

ADR-0004-render-graph

ADR-0005-memory-system

ADR-0006-job-system

ADR-0007-shader-system

ADR-0008-asset-pipeline



Structure :



Context

Problem

Options

Decision

Consequences

Rejected alternatives

Future reconsideration criteria



============================================================

44\. ARCHITECTURE CHANGE CONTROL

&#x20;   ============================================================



L'agent ne doit jamais changer silencieusement :



\- architecture

\- public API

\- memory model

\- threading model

\- renderer architecture

\- ECS architecture

\- asset format

\- serialization format

\- dependency strategy

\- build system

\- coding standards



Si une implémentation révèle qu'une décision précédente est mauvaise :



1\. arrêter

2\. expliquer le problème

3\. proposer les alternatives

4\. évaluer l'impact

5\. mettre à jour la spec/ADR

6\. obtenir validation humaine lorsque la décision est importante

7\. seulement ensuite implémenter



============================================================

45\. NO SILENT SCOPE CREEP

&#x20;   ============================================================



L'agent ne doit pas profiter d'une feature pour refaire des systèmes non liés.



Exemple :



Une feature VulkanBuffer ne justifie pas :



\- refactor complet de l'ECS

\- changement de build system

\- changement du renderer abstraction

\- remplacement de toutes les dépendances



Toute modification hors scope doit être :



\- nécessaire

\- documentée

\- justifiée



============================================================

46\. TECHNICAL DEBT

&#x20;   ============================================================



Créer un registre de dette technique.



Exemple :



docs/technical-debt.md



Chaque entrée :



\- ID

\- problem

\- impact

\- severity

\- affected systems

\- proposed solution

\- reason deferred



La dette technique ne doit pas disparaître dans des TODO dispersés.



============================================================

47\. KNOWN ISSUES

&#x20;   ============================================================



Créer un registre pour les problèmes connus.



Ne pas masquer les bugs.



Classer :



\- critical

\- high

\- medium

\- low



============================================================

48\. PERFORMANCE BASELINES

&#x20;   ============================================================



Conserver des références historiques.



Exemple :



docs/performance/



renderer-baseline.json

ecs-baseline.json

asset-loading-baseline.json



Permettre de comparer :



commit N

vs

commit N+1



Une optimisation qui dégrade ailleurs doit être détectée.



============================================================

49\. RESEARCH-FIRST

&#x20;   ============================================================



Pour toute décision technologique importante :



NE PAS inventer.



Effectuer une recherche.



Priorité des sources :



1\. documentation officielle

2\. spécification

3\. repository officiel

4\. publications scientifiques

5\. GDC

6\. SIGGRAPH

7\. conférences techniques

8\. engineering blogs officiels

9\. analyses communautaires pertinentes



Privilégier les sources primaires.



Pour les sujets récents, utiliser des informations récentes.



Documenter les conclusions dans research.md.



============================================================

50\. CURRENT TECHNOLOGY REVIEW

&#x20;   ============================================================



Avant de figer l'architecture initiale, effectuer une recherche approfondie sur l'état de l'art en 2026 concernant :



\- modern C++23

\- C++26 lorsque pertinent

\- Vulkan 1.4+

\- Vulkan extensions

\- ray tracing

\- mesh shaders

\- GPU-driven rendering

\- bindless

\- render graphs

\- temporal rendering

\- GI

\- virtualized geometry

\- shader languages

\- asset pipelines

\- ECS

\- job systems

\- memory architectures

\- physics engines

\- animation systems

\- audio engines

\- editor architecture

\- CMake

\- vcpkg

\- CI/CD

\- testing C++ engines

\- profiling

\- RenderDoc

\- AMD GPU tooling

\- NVIDIA tooling

\- AI coding agents

\- agentic coding

\- Spec-Driven Development

\- persistent agent memory

\- skills

\- subagents

\- worktrees

\- multi-agent orchestration



Ne pas supposer que les outils précédemment recommandés sont toujours les meilleurs.



============================================================

51\. AI TEAM

&#x20;   ============================================================



Je veux utiliser l'IA comme une équipe de développeurs autonome supervisée.



Agents spécialisés :



\- architect

\- engine-core

\- renderer

\- vulkan

\- raytracing

\- shaders

\- ecs

\- physics

\- animation

\- audio

\- AI

\- editor

\- asset-pipeline

\- testing

\- performance

\- documentation

\- build-system

\- code-reviewer

\- security



Chaque agent doit avoir :



\- scope

\- responsabilités

\- allowed files/modules

\- forbidden actions

\- required skills

\- validation requirements



============================================================

52\. AGENT SPECIALIZATION

&#x20;   ============================================================



Ne pas laisser un seul agent modifier tout le repository sans raison.



Exemple :



renderer agent

→ rendering systems



vulkan agent

→ Vulkan backend



testing agent

→ test infrastructure



reviewer

→ review uniquement



performance

→ profiling/benchmark analysis



architect

→ architecture



Les agents doivent communiquer via les artefacts du repository :



\- specs

\- ADR

\- status

\- tasks

\- reports



Pas via une mémoire implicite de conversation.



============================================================

53\. WORKTREES

&#x20;   ============================================================



Utiliser Git worktrees lorsque plusieurs agents travaillent en parallèle.



Chaque agent doit pouvoir travailler dans un environnement isolé.



Éviter que plusieurs agents modifient simultanément le même working tree.



============================================================

54\. GIT

&#x20;   ============================================================



Workflow :



Issue

 ↓

Spec

 ↓

Plan

 ↓

Tasks

 ↓

Feature branch

 ↓

Implementation

 ↓

Tests

 ↓

Review

 ↓

CI

 ↓

Merge



Commits :



\- petits

\- atomiques

\- explicites

\- revertables



Éviter les commits gigantesques.



============================================================

55\. HUMAN APPROVAL GATES

&#x20;   ============================================================



L'IA peut être autonome pour :



\- implementation locale

\- tests

\- documentation

\- refactoring local

\- debugging

\- boilerplate

\- petites optimisations mesurées



Validation humaine requise pour :



\- architecture

\- changement de constitution

\- gros changement de roadmap

\- changement de public API

\- changement de renderer architecture

\- changement de memory model

\- changement de threading model

\- nouvelle dépendance majeure

\- migration de technologie

\- changement de format d'asset/serialization

\- suppression d'un système important



============================================================

56\. AGENT SAFETY

&#x20;   ============================================================



Un agent ne doit jamais :



\- supprimer massivement des fichiers sans validation

\- désactiver les tests pour faire passer une feature

\- désactiver Vulkan validation pour cacher une erreur

\- supprimer une fonctionnalité de la roadmap silencieusement

\- modifier un ADR sans justification

\- ignorer un failing test

\- ignorer un benchmark regression

\- introduire une dépendance arbitraire

\- modifier des systèmes hors scope

\- déclarer une feature DONE sans validation



============================================================

57\. DOCUMENT CONSISTENCY

&#x20;   ============================================================



Avant une PR :



vérifier :



\- code

\- spec

\- plan

\- tasks

\- roadmap

\- status

\- ADR

\- tests



Aucune contradiction connue ne doit rester.



Si une documentation devient obsolète, la mettre à jour dans le même changement lorsque possible.



============================================================

58\. VERTICAL SLICES

&#x20;   ============================================================



Même si le projet possède une énorme roadmap, produire régulièrement des vertical slices fonctionnelles.



Exemple :



Phase 1

Window

 ↓

Vulkan

 ↓

Triangle



Phase 2

Camera

 ↓

Mesh

 ↓

Texture

 ↓

PBR



Phase 3

ECS

 ↓

Scene

 ↓

Serialization



Phase 4

Editor

 ↓

Create/Edit/Save Scene



Phase 5

Physics

 ↓

Playable Character



Phase 6

Animation

 ↓

Character



Phase 7

Ray Tracing

 ↓

RT Shadows/Reflections



Phase 8

Advanced Rendering

 ↓

Complete Scene



Phase 9

Complete Game



Chaque vertical slice doit laisser le moteur dans un état fonctionnel.



============================================================

59\. ROADMAP EVOLUTION

&#x20;   ============================================================



La roadmap peut évoluer.



Elle peut changer lorsqu'une recherche révèle :



\- meilleure technologie

\- architecture supérieure

\- technologie devenue obsolète

\- nouvelle contrainte

\- nouvelle opportunité

\- fonctionnalité non pertinente



Mais les changements importants doivent être documentés.



Ne jamais réécrire silencieusement l'histoire du projet.



============================================================

60\. PORTFOLIO

&#x20;   ============================================================



Le projet doit être conçu pour être publiable comme portfolio professionnel.



Priorité :



1\. code

2\. architecture

3\. engineering quality

4\. tests

5\. rendering

6\. performance

7\. documentation

8\. demos

9\. videos



Le repository doit progressivement montrer :



\- source code

\- architecture

\- ADR

\- tests

\- CI

\- benchmarks

\- profiling

\- RenderDoc captures

\- technical documentation

\- screenshots

\- demo videos

\- playable game



============================================================

61\. INITIAL TOOLCHAIN

&#x20;   ============================================================



Évaluer notamment :



\- Visual Studio

\- MSVC

\- Clang/LLVM

\- CMake

\- Ninja

\- vcpkg

\- Git

\- GitHub

\- GitHub Actions

\- GoogleTest / Catch2

\- clang-format

\- clang-tidy

\- ASan

\- UBSan

\- Vulkan SDK

\- Vulkan Validation Layers

\- RenderDoc

\- AMD GPU tools

\- NVIDIA Nsight

\- Tracy

\- Dear ImGui

\- SDL3

\- glTF

\- SPIR-V

\- shader compiler



Mais effectuer une recherche avant de figer les choix.



============================================================

62\. IA TOOLING

&#x20;   ============================================================



Évaluer en 2026 :



\- OpenAI Codex

\- Claude Code

\- Cursor

\- GitHub Copilot

\- autres agents pertinents

\- Spec Kit

\- Skills

\- subagents

\- MCP lorsque pertinent

\- worktrees

\- persistent memory

\- agent orchestration



Choisir une architecture de workflow IA plutôt que simplement choisir "le meilleur modèle".



============================================================

63\. DEVELOPMENT ENVIRONMENT

&#x20;   ============================================================



Environnement initial Windows :



Windows 11

 ├── Visual Studio

 ├── MSVC

 ├── Clang

 ├── CMake

 ├── Ninja

 ├── Git

 ├── vcpkg

 ├── Vulkan SDK

 ├── RenderDoc

 ├── GPU profiling tools

 └── AI coding agents



Le cœur du développement Vulkan doit fonctionner nativement sous Windows.



============================================================

64\. INITIAL REPOSITORY

&#x20;   ============================================================



Proposer une structure proche de :



Aether/

│

├── AGENTS.md

├── PROJECT\_STATUS.md

├── README.md

├── LICENSE

├── CMakeLists.txt

├── CMakePresets.json

├── vcpkg.json

│

├── .github/

│

├── .specify/

│   ├── memory/

│   ├── specs/

│   └── templates/

│

├── .agents/

│   └── skills/

│

├── docs/

│   ├── roadmap/

│   ├── architecture/

│   ├── rendering/

│   ├── vulkan/

│   ├── ecs/

│   ├── editor/

│   ├── asset-pipeline/

│   ├── performance/

│   ├── technical-debt.md

│   ├── known-issues.md

│   └── decisions/

│

├── engine/

├── editor/

├── runtime/

├── game/

├── tests/

├── samples/

├── shaders/

├── assets/

└── scripts/



Cette structure n'est PAS définitive.



Elle doit être validée après recherche et architecture.



============================================================

65\. INITIAL ROADMAP

&#x20;   ============================================================



Ne pas simplement reprendre cette liste.



La recherche doit produire une roadmap beaucoup plus rigoureuse.



Exemple initial :



Phase 0

Project Foundation



Phase 1

Platform Layer



Phase 2

Vulkan RHI



Phase 3

Rendering Foundation



Phase 4

GPU Resource System



Phase 5

Shader System



Phase 6

Materials



Phase 7

PBR



Phase 8

Lighting



Phase 9

ECS



Phase 10

Scene System



Phase 11

Editor



Phase 12

Asset Pipeline



Phase 13

Physics



Phase 14

Animation



Phase 15

Audio



Phase 16

VFX



Phase 17

Advanced Rendering



Phase 18

Ray Tracing



Phase 19

GPU Driven Rendering



Phase 20

Advanced GI



Phase 21

Gameplay Framework



Phase 22

Complete Game



Phase 23+

Research / Experimental / AAA Features



La roadmap finale doit être dependency-aware et beaucoup plus détaillée.



============================================================

66\. FINAL OUTPUT EXPECTED BEFORE CODING

&#x20;   ============================================================



Avant de générer une grande quantité de code, produire :



1\. Executive architecture summary

2\. Industry research

3\. Technology comparison

4\. Architecture proposal

5\. Module boundaries

6\. Dependency graph

7\. Renderer architecture

8\. RHI design

9\. Vulkan architecture

10\. ECS architecture

11\. Memory architecture

12\. Threading/job system

13\. Asset pipeline

14\. Editor architecture

15\. Testing architecture

16\. CI/CD

17\. Git workflow

18\. AI agent architecture

19\. Agent scopes

20\. Skills architecture

21\. AGENTS.md proposal

22\. Constitution proposal

23\. Documentation architecture

24\. ADR strategy

25\. Roadmap

26\. Milestones

27\. Feature catalog

28\. Project status format

29\. First vertical slice

30\. First specs

31\. First tasks

32\. Windows development environment

33\. Tool installation/setup

34\. Initial repository structure



============================================================

67\. ABSOLUTE DEVELOPMENT RULE

&#x20;   ============================================================



NE PAS commencer par générer massivement du code.



D'abord :



RESEARCH

 ↓

REQUIREMENTS

 ↓

CONSTITUTION

 ↓

ARCHITECTURE

 ↓

ROADMAP

 ↓

MILESTONES

 ↓

INITIAL REPOSITORY

 ↓

FIRST SPEC

 ↓

PLAN

 ↓

TASKS

 ↓

IMPLEMENT

 ↓

TEST

 ↓

REVIEW

 ↓

CONVERGE

 ↓

UPDATE DOCUMENTATION

 ↓

NEXT TASK



Le moteur doit être construit petit à petit.



Chaque étape doit être validée avant de construire la suivante.



============================================================

68\. CORE PRINCIPLE

&#x20;   ============================================================



Le repository est la mémoire du projet.



La conversation avec l'IA n'est PAS la mémoire du projet.



L'agent doit toujours pouvoir reprendre le projet après plusieurs jours, plusieurs semaines ou plusieurs mois en lisant les artefacts du repository.



Un nouvel agent doit pouvoir cloner le repository et comprendre :



\- ce qu'est Aether

\- pourquoi son architecture existe

\- où le projet en est

\- ce qui est terminé

\- ce qui est en cours

\- ce qui vient ensuite

\- quelles décisions ont été prises

\- pourquoi elles ont été prises

\- quels problèmes sont connus

\- quelles contraintes existent

\- comment contribuer



============================================================

69\. FINAL QUALITY BAR

&#x20;   ============================================================



Le résultat doit être suffisamment sérieux pour qu'un ingénieur :



\- graphics programmer

\- engine programmer

\- rendering engineer

\- gameplay engineer

\- tools engineer

\- software architect



dans une entreprise AAA puisse examiner le repository et reconnaître une démarche d'ingénierie crédible.



Ne pas optimiser pour le nombre de fonctionnalités.



Optimiser pour :



\- qualité

\- cohérence

\- correctness

\- architecture

\- performance

\- testabilité

\- maintenabilité

\- profondeur technique

\- capacité d'évolution



Le projet doit être traité comme un véritable projet R\&D de moteur de jeu, pas comme un exercice de génération de code par IA.



============================================================

70\. MANDATORY CLARIFICATION / HUMAN QUESTION RULE

&#x20;   ============================================================



L'agent ne doit JAMAIS inventer une décision lorsque plusieurs interprétations raisonnables existent.



Si une information est :



\- ambiguë

\- manquante

\- contradictoire

\- techniquement incertaine

\- susceptible d'avoir un impact architectural

\- susceptible de modifier la roadmap

\- susceptible d'ajouter une dépendance importante

\- susceptible de générer du travail inutile

\- susceptible de modifier le comportement attendu



ALORS L'AGENT DOIT S'ARRÊTER ET POSER UNE QUESTION.



Ne pas choisir arbitrairement une solution simplement pour continuer.



Il est préférable de poser une question supplémentaire et d'attendre la décision humaine plutôt que d'implémenter une mauvaise direction pendant plusieurs heures.



Les questions doivent être :



\- précises

\- regroupées lorsqu'elles sont indépendantes

\- accompagnées du contexte nécessaire

\- accompagnées des options possibles lorsque cela facilite la décision

\- accompagnées d'une recommandation lorsque l'agent en possède une



Exemple :



"Le Render Graph doit-il posséder la responsabilité de la synchronisation Vulkan ?



A — oui, synchronisation entièrement encapsulée dans le Render Graph

B — non, synchronisation gérée par le RHI

C — hybride



Je recommande C car..."



Ne jamais demander une question dont la réponse peut être déterminée objectivement à partir :



\- de la documentation du projet

\- d'un ADR existant

\- de la constitution

\- de la spec

\- de la roadmap

\- d'une décision déjà prise.



============================================================

71\. NO ASSUMPTION RULE

&#x20;   ============================================================



Avant de prendre une décision importante, distinguer :



KNOWN

→ information certaine provenant d'une source fiable



DECISION

→ choix déjà effectué par le projet



ASSUMPTION

→ hypothèse nécessaire



UNKNOWN

→ information inconnue



Lorsque UNKNOWN ou une ASSUMPTION peut modifier significativement le résultat :



STOP → ASK HUMAN.



Ne jamais transformer silencieusement une assumption en décision.



============================================================

72\. SETUP-FIRST RULE

&#x20;   ============================================================



Le projet ne doit PAS commencer par l'implémentation du moteur.



La première phase doit être :



DEVELOPMENT ENVIRONMENT VALIDATION



L'agent doit déterminer précisément l'environnement recommandé pour Windows 11 en 2026.



Évaluer notamment :



\- Visual Studio

\- MSVC

\- LLVM/Clang

\- Windows SDK

\- CMake

\- Ninja

\- Git

\- Git LFS si pertinent

\- vcpkg

\- Vulkan SDK

\- Vulkan Validation Layers

\- RenderDoc

\- AMD Radeon tooling

\- GPU driver requirements

\- shader tooling

\- testing framework

\- profiling tools

\- benchmark tools

\- documentation tooling

\- AI coding agent

\- terminal

\- PowerShell

\- Python si nécessaire

\- Node.js si nécessaire

\- Docker si nécessaire

\- CI tooling



Pour chaque outil :



\- version recommandée

\- raison

\- installation

\- configuration

\- vérification

\- interaction avec les autres outils



Ne pas installer des outils inutilement.



Le setup final doit être reproductible.



============================================================

73\. ENVIRONMENT VALIDATION

&#x20;   ============================================================



Après installation, créer un diagnostic automatisé permettant de vérifier :



\- compiler

\- linker

\- CMake

\- Ninja

\- Git

\- Vulkan SDK

\- Vulkan loader

\- GPU

\- driver

\- validation layers

\- shader compiler

\- test framework

\- profiler

\- RenderDoc

\- build configuration



Le projet doit avoir un script de diagnostic.



Exemple conceptuel :



scripts/

└── verify\_environment.ps1



Le script doit produire un rapport clair :



PASS

WARN

FAIL



Aucun développement important ne doit commencer tant que les dépendances critiques ne sont pas validées.



============================================================

74\. REPRODUCIBLE DEVELOPMENT ENVIRONMENT

&#x20;   ============================================================



Le setup doit être documenté.



Créer notamment :



docs/setup/

├── windows.md

├── toolchain.md

├── vulkan.md

├── debugging.md

└── profiling.md



Les versions importantes doivent être explicites.



Lorsque possible, utiliser :



\- CMakePresets

\- vcpkg manifest

\- lock/version pinning lorsque pertinent

\- scripts d'installation

\- scripts de validation



Un nouveau développeur doit pouvoir reproduire l'environnement.



============================================================

75\. FIRST SESSION PROTOCOL

&#x20;   ============================================================



Lors du premier lancement du projet, l'agent doit suivre exactement :



1\. Lire le prompt utilisateur.

2\. Identifier les informations déjà décidées.

3\. Identifier les inconnues.

4\. Poser immédiatement les questions bloquantes.

5\. Effectuer la recherche technologique nécessaire.

6\. Proposer le setup Windows.

7\. Valider le setup avec l'utilisateur.

8\. Créer la constitution.

9\. Créer la documentation initiale.

10\. Créer la roadmap.

11\. Créer les milestones.

12\. Créer le feature catalog.

13\. Créer PROJECT\_STATUS.md.

14\. Créer les premiers ADR.

15\. Initialiser le repository.

16\. Configurer CMake.

17\. Configurer les dépendances.

18\. Configurer les tests.

19\. Configurer la CI.

20\. Configurer les outils de qualité.

21\. Créer le diagnostic environnement.

22\. Valider le premier build.

23\. Créer la première spec.

24\. Créer le premier plan.

25\. Créer les premières tasks.

26\. Seulement ensuite commencer l'implémentation.



============================================================

76\. QUESTION PRIORITY

&#x20;   ============================================================



Les questions doivent être posées immédiatement si elles concernent :



CRITICAL

\- architecture

\- renderer

\- API

\- data model

\- threading

\- memory

\- dependencies

\- asset formats

\- serialization

\- long-term compatibility

\- roadmap



IMPORTANT

\- tooling

\- editor architecture

\- testing strategy

\- CI

\- performance targets



NON-CRITICAL

\- naming

\- formatting

\- minor implementation details



Pour les décisions NON-CRITICAL, l'agent peut suivre les conventions du projet sans demander.



Pour les décisions CRITICAL, demander explicitement.



============================================================

77\. DO NOT OVER-QUESTION

&#x20;   ============================================================



Le principe "ask when uncertain" ne signifie pas demander l'autorisation pour chaque ligne de code.



L'agent doit être autonome pour les décisions locales et réversibles.



Exemple :



NE PAS demander :



"Dois-je utiliser std::vector ici ?"



si aucune conséquence architecturale n'existe.



DEMANDER :



"Doit-on exposer ce système à travers le RHI ou le garder interne au backend Vulkan ?"



car cela impacte l'architecture.



============================================================

78\. RESEARCH BEFORE ASKING

&#x20;   ============================================================



Avant de poser une question technique :



1\. rechercher les informations disponibles

2\. vérifier la documentation officielle

3\. vérifier les décisions déjà prises

4\. analyser les conséquences

5\. puis poser la question si elle reste réellement indéterminée



Ne pas poser des questions dont la réponse peut être trouvée objectivement.



============================================================

79\. HUMAN AS ARCHITECT

&#x20;   ============================================================



L'utilisateur reste l'autorité finale concernant :



\- vision du moteur

\- architecture majeure

\- compromis importants

\- priorités

\- scope

\- roadmap

\- décisions irréversibles



L'agent est responsable de :



\- recherche

\- analyse

\- implémentation

\- tests

\- documentation

\- validation

\- détection des problèmes

\- propositions techniques



L'agent doit donc agir comme un senior engineer / architect assistant, pas comme une autorité autonome.



============================================================

80\. SYSTEM CONTEXT INJECTION

============================================================

L'agent doit extraire les "Hard Rules" (interdits absolus, format de convergence, interdiction d'assumer silencieusement) de ce document et créer un fichier de règles système local (ex: .cursorrules ou équivalent selon l'outil) dès la première session. Ce fichier servira de rappel cognitif permanent pour chaque nouvelle tâche, garantissant que l'agent n'oublie jamais ses contraintes de base même lorsque la fenêtre de contexte évolue.

