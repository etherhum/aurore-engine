// foliage_shadow.vert.slang - The opaque shadow caster vertex stage of the culled plants (0038:T003a, ADR-0037 section 5):
// shadow_depth.vert.slang's FOLIAGE = 1 permutation, which bends them in the scene's wind (wind.slang).
// Its own file rather than a permutation axis so the existing outputs keep their names.
#define INSTANCED_TRANSFORM 1
#define FOLIAGE 1
#include "shadow_depth.vert.slang"
