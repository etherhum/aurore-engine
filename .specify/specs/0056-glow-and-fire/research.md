# Research: 0056 - Glow and fire

The [research of 0055](../0055-time-of-day/research.md) covers the whole objective: what the engine has, the content and the risks. For this feature:

- **No glow today.** No shader and no field of `MaterialParams` names one, so a lamp lights its surroundings and stays dark.
- **Particles** already stand in their own image with fog, haze and exposure for each ([ADR-0056](../../../docs/decisions/ADR-0056-particles.md)). Flames and embers can join it.
- **Point lights** cast no shadow, so neither does a fire's light.
- **Not researched yet:** the filter of the halo and the strength of a flame in cd/m². T002 and T003 look them up before they choose, and record their sources here.
