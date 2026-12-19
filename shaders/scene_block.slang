// The scene block (ADR-0043 Decisions 2 and 5, 0044:T008): the records of what is drawn, read by the
// vertex and fragment stages of the view and of the shadow cascades alike: the material table, the
// terrain's layers and the vegetation with its wind. SceneRenderer gives it whole; a frame without
// a terrain or vegetation holds zeroed records. A compute pass that reads one of these records
// names it in its own block.
//
// slangc numbers the sets of each stage by the order of its declarations, and the two stages of a
// pipeline must agree on a block they share: include this file before any other block, so the scene
// block is always the first.
import layouts.material;
import layouts.terrain;
import layouts.vegetation;

struct SceneResources {
    StructuredBuffer<MaterialParams> materials; // kMaxMaterials, by the draw's material_index
    StructuredBuffer<TerrainParams> terrain;       // one record
    StructuredBuffer<VegetationParams> vegetation; // one record
};

ParameterBlock<SceneResources> scene;
