# AuroreShaders.cmake
#
# Build-time Slang shader compilation (SPIR-V, and Metal libraries too on
# macOS), per ADR-0007, ADR-0043 Decision 4 and .specify/specs/0005-shader-system/plan.md.
#
# T002 covered the single-permutation, no-reflection-consumption case.
# T009 (this version) adds permutation support (R3): each source may
# have a sibling `<source-file-name>.json` metadata file (per the
# format decided in plan.md, "Permutation metadata format - decision"),
# e.g.:
#
#   { "permutations": { "USE_ALPHA_TEST": ["0", "1"] } }
#
# which is enumerated into its full cartesian product (one -D<KEY>=
# <VALUE> combination per compiled variant), using CMake's native JSON
# support (string(JSON ...), available since CMake 3.19 - this project
# requires >= 3.28) rather than re-invoking a C++ tool at configure
# time. A source with no sibling metadata file (or an empty
# "permutations" object) compiles exactly once, with no -D flags at
# all - unchanged from T002's behavior.
#
# The enumeration order is: alphabetical by key name (CMake's
# string(JSON MEMBER ...) enumerates object members in sorted order,
# not JSON source/insertion order - verified empirically), then value
# order within each key (array order is preserved). This differs from
# engine/shader_system's enumerate_permutations() (permutation.hpp/.cpp,
# T005), which preserves whatever order its caller's std::vector<
# PermutationKey> is in - nothing in the C++ side parses this sibling
# JSON directly today, so there is no cross-language ordering
# requirement to keep in sync (see plan.md). What matters here is that
# CMake's own order is deterministic and reproducible across configure
# runs (it is - same input JSON always yields the same order), which is
# sufficient for build caching.

# Locate slangc: bundled with the Vulkan SDK (see docs/setup/toolchain.md), or the pinned one
# that scripts/bootstrap_mac.sh installs and names in AURORE_SLANGC (docs/setup/macos.md).
if (DEFINED ENV{AURORE_SLANGC})
    set(AURORE_SLANGC_EXECUTABLE "$ENV{AURORE_SLANGC}" CACHE FILEPATH "The Slang compiler" FORCE)
endif()
find_program(AURORE_SLANGC_EXECUTABLE
    NAMES slangc
    HINTS "$ENV{VULKAN_SDK}/Bin"
)

if (NOT AURORE_SLANGC_EXECUTABLE)
    message(FATAL_ERROR
        "aurore_compile_shaders: slangc not found. On Windows it ships with the "
        "Vulkan SDK (see docs/setup/toolchain.md) - ensure VULKAN_SDK "
        "is set and points at an SDK version that bundles slangc. On macOS "
        "run scripts/bootstrap_mac.sh install and configure with scripts/dev.sh."
    )
endif()

# Apple's Metal compiler, for the libraries. xcrun finds it at every call, because it lives in a
# component whose path changes at each start of the Mac. The version file rebuilds the libraries
# after an update of the component.
if (APPLE)
    if (DEFINED ENV{DEVELOPER_DIR})
        set(_developer_dir "$ENV{DEVELOPER_DIR}")
        set(AURORE_DEVELOPER_DIR "${_developer_dir}" CACHE PATH "The Xcode that compiles the Metal libraries" FORCE)
    elseif (NOT AURORE_DEVELOPER_DIR)
        execute_process(COMMAND /usr/bin/xcode-select -p
            OUTPUT_VARIABLE _developer_dir OUTPUT_STRIP_TRAILING_WHITESPACE)
        set(AURORE_DEVELOPER_DIR "${_developer_dir}" CACHE PATH "The Xcode that compiles the Metal libraries")
    endif()
    set(_aurore_metal "${CMAKE_COMMAND}" -E env "DEVELOPER_DIR=${AURORE_DEVELOPER_DIR}"
        /usr/bin/xcrun --sdk macosx metal)
    execute_process(COMMAND ${_aurore_metal} --version
        RESULT_VARIABLE _metal_result OUTPUT_VARIABLE _metal_version ERROR_VARIABLE _metal_version)
    if (NOT _metal_result EQUAL 0)
        message(FATAL_ERROR "The Metal toolchain of ${AURORE_DEVELOPER_DIR} is missing. Run "
            "scripts/bootstrap_mac.sh check, then configure with scripts/dev.sh.\n${_metal_version}")
    endif()
    # Its first line. The others name that changing path.
    string(REGEX MATCH "^[^\n]*" _metal_version "${_metal_version}")
    set(_aurore_metal_version_file "${CMAKE_BINARY_DIR}/metal_version.txt")
    file(CONFIGURE OUTPUT "${_aurore_metal_version_file}" CONTENT "${_metal_version}\n")
endif()

# _aurore_enumerate_permutations(<json-content> <out-var>)
#
# Reads the top-level "permutations" object (if any) out of
# `json-content` and writes the cartesian product of all its key/value
# axes into `out-var`, as a CMake list of combination strings. Each
# combination string is itself a list of "KEY=VALUE" pairs joined by
# "|" (a delimiter that cannot collide with CMake's own ";" list
# separator or with slangc's own syntax), e.g. "A=0|B=1". A shader with
# no permutation keys yields a single-element list containing the
# literal string "__AURORE_NO_PERMUTATION__" (a real empty string
# cannot be stored as a CMake list element without being silently
# dropped - see _aurore_split_combination for how this is unpacked).
function(_aurore_enumerate_permutations JSON_CONTENT OUT_VAR)
    set(_combinations "__AURORE_NO_PERMUTATION__")

    string(JSON _permutations_len ERROR_VARIABLE _err LENGTH "${JSON_CONTENT}" "permutations")
    if (_err OR NOT _permutations_len)
        set(${OUT_VAR} "${_combinations}" PARENT_SCOPE)
        return()
    endif()

    math(EXPR _last_key_index "${_permutations_len} - 1")
    foreach (_key_index RANGE ${_last_key_index})
        string(JSON _key_name MEMBER "${JSON_CONTENT}" "permutations" ${_key_index})
        string(JSON _values_len LENGTH "${JSON_CONTENT}" "permutations" "${_key_name}")

        if (_values_len EQUAL 0)
            message(FATAL_ERROR "aurore_compile_shaders: permutation key '${_key_name}' has no values")
        endif()

        math(EXPR _last_value_index "${_values_len} - 1")
        set(_new_combinations "")
        foreach (_combo ${_combinations})
            foreach (_value_index RANGE ${_last_value_index})
                string(JSON _value GET "${JSON_CONTENT}" "permutations" "${_key_name}" ${_value_index})
                set(_define "${_key_name}=${_value}")
                if (_combo STREQUAL "__AURORE_NO_PERMUTATION__")
                    list(APPEND _new_combinations "${_define}")
                else()
                    list(APPEND _new_combinations "${_combo}|${_define}")
                endif()
            endforeach()
        endforeach()
        set(_combinations "${_new_combinations}")
    endforeach()

    set(${OUT_VAR} "${_combinations}" PARENT_SCOPE)
endfunction()

# aurore_compile_shaders(<target> ENTRY_POINT <name> SOURCES <src1> [<src2> ...])
#
# Compiles each Slang source file to SPIR-V (profile spirv_1_6, matching
# the Vulkan 1.2/1.3 feature baseline verified in M3), once per
# permutation combination declared in its sibling metadata JSON (see
# above; no metadata file = exactly one compile, no -D flags), into
# ${CMAKE_CURRENT_BINARY_DIR}/shaders/. Output naming: `<source-file-
# name>.spv` when unpermuted, or `<source-file-name>.<KEY>=<VALUE>
# [,...].spv` per combination (plan.md) - the suffix uses the same
# "KEY=VALUE,KEY2=VALUE2" format as
# PermutationCombination::suffix() (T005). Makes <target> depend on a
# custom target that builds every compiled variant. Each source's own
# directory is added as a Slang module search path (`-I`) so sibling
# `import`-able modules resolve correctly.
#
# Manifest: the same directory gets a manifest.json (version 1), read by
# shader_system::ShaderLibrary - the only code that knows these file names.
# Each permutation is one entry: logical name (the source name without
# .slang), defines, stage (from the .vert/.frag/.comp part of the name),
# entry point, and per format the code and reflection files. Call this
# function at most once per directory: the manifest is the directory's.
#
# Metal libraries (macOS, 0047:T007): each variant is also compiled to
# <variant>.metal by slangc and to <variant>.metallib by Apple's compiler,
# with its own reflection. This is the manifest's "metallib" format; its
# "entry" is the function's name there, since Metal reserves `main` and
# slangc writes main_0. A failure removes the earlier library, so a stale
# one is never loaded.
#
# Dependency tracking: each compiled variant also gets a depfile
# (`-depfile`) capturing every module the source transitively imports,
# consumed by CMake's DEPFILE mechanism (Ninja generators only) so
# editing an imported module correctly triggers recompilation of every
# shader (and every permutation of it) that imports it.
# Matrix layout: always `-matrix-layout-row-major`. Confusingly, Slang's
# "row-major"/"column-major" compiler-flag terminology is the *opposite*
# of SPIR-V/GLSL's (see research.md/ADR-0007) - this flag is what
# produces the `ColMajor` SPIR-V decoration / GLSL `column_major`
# qualifier matching glm::mat4's default memory layout (column-major),
# which is what all of Aurore's C++ side (push constants, etc.) assumes.
# Verified empirically (T012) by inspecting slangc's `-target glsl`
# output against textured_mesh.vert.slang's push constant matrix -
# also verified that Slang's `mul(matrix, vector)` emits `vector *
# matrix` (row-vector convention) regardless of argument order in
# source, which is why textured_mesh.vert.slang writes
# `mul(vector, matrix)` to get the `matrix * vector` (column-vector)
# result matching the original GLSL shader's semantics.
function(aurore_compile_shaders TARGET_NAME)
    cmake_parse_arguments(ARG "" "ENTRY_POINT" "SOURCES" ${ARGN})

    if (NOT ARG_SOURCES)
        message(FATAL_ERROR "aurore_compile_shaders(${TARGET_NAME}): no SOURCES given")
    endif()

    if (NOT ARG_ENTRY_POINT)
        set(ARG_ENTRY_POINT "main")
    endif()

    get_property(_manifest_owner DIRECTORY PROPERTY _AURORE_SHADER_MANIFEST_OWNER)
    if (_manifest_owner)
        message(FATAL_ERROR "aurore_compile_shaders(${TARGET_NAME}): ${_manifest_owner} already "
            "owns this directory's shader manifest")
    endif()
    set_property(DIRECTORY PROPERTY _AURORE_SHADER_MANIFEST_OWNER "${TARGET_NAME}")

    set(_output_dir "${CMAKE_CURRENT_BINARY_DIR}/shaders")
    file(MAKE_DIRECTORY "${_output_dir}")

    set(_all_outputs "")
    set(_manifest_entries "")
    foreach (_src ${ARG_SOURCES})
        get_filename_component(_src_abs "${_src}" ABSOLUTE)
        get_filename_component(_src_name "${_src}" NAME)
        get_filename_component(_src_dir "${_src_abs}" DIRECTORY)

        if (_src_name MATCHES "^(.+\\.vert)\\.slang$")
            set(_stage vertex)
        elseif (_src_name MATCHES "^(.+\\.frag)\\.slang$")
            set(_stage fragment)
        elseif (_src_name MATCHES "^(.+\\.comp)\\.slang$")
            set(_stage compute)
        else()
            message(FATAL_ERROR "aurore_compile_shaders(${TARGET_NAME}): ${_src_name} is not named "
                "<name>.<vert|frag|comp>.slang")
        endif()
        set(_logical_name "${CMAKE_MATCH_1}")

        set(_metadata_path "${_src_abs}.json")
        set(_combinations "__AURORE_NO_PERMUTATION__")
        if (EXISTS "${_metadata_path}")
            file(READ "${_metadata_path}" _metadata_content)
            _aurore_enumerate_permutations("${_metadata_content}" _combinations)
            # Editing the metadata file (adding/removing/changing
            # permutation keys or values) must trigger a reconfigure,
            # since the set of compiled variants is decided here, at
            # configure time - not just at build time like the .slang
            # source itself (tracked via DEPENDS/DEPFILE below).
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_metadata_path}")
        endif()

        foreach (_combo ${_combinations})
            set(_defines "")
            set(_suffix "")
            set(_manifest_defines "")
            if (NOT _combo STREQUAL "__AURORE_NO_PERMUTATION__")
                string(REPLACE "|" ";" _combo_pairs "${_combo}")
                foreach (_pair ${_combo_pairs})
                    list(APPEND _defines "-D${_pair}")
                    string(REGEX REPLACE "^([^=]*)=(.*)$" "\"\\1\": \"\\2\"" _define_json "${_pair}")
                    list(APPEND _manifest_defines "${_define_json}")
                endforeach()
                string(REPLACE "|" "," _suffix "${_combo}")
                list(JOIN _manifest_defines ", " _manifest_defines)
            endif()

            if (_suffix STREQUAL "")
                set(_variant_name "${_src_name}")
            else()
                set(_variant_name "${_src_name}.${_suffix}")
            endif()

            set(_out_spv "${_output_dir}/${_variant_name}.spv")
            set(_out_dep "${_output_dir}/${_variant_name}.d")
            set(_out_json "${_output_dir}/${_variant_name}.json")

            add_custom_command(
                OUTPUT "${_out_spv}"
                COMMAND "${AURORE_SLANGC_EXECUTABLE}"
                    "${_src_abs}"
                    -target spirv
                    -profile spirv_1_6
                    -entry "${ARG_ENTRY_POINT}"
                    -matrix-layout-row-major
                    -I "${_src_dir}"
                    ${_defines}
                    -depfile "${_out_dep}"
                    -reflection-json "${_out_json}"
                    -o "${_out_spv}"
                DEPENDS "${_src_abs}"
                DEPFILE "${_out_dep}"
                BYPRODUCTS "${_out_json}"
                COMMENT "slangc: ${_src_name} -> ${_variant_name}.spv"
                VERBATIM
            )
            list(APPEND _all_outputs "${_out_spv}")
            set(_metal_format "")
            if (APPLE)
                set(_out_metal "${_output_dir}/${_variant_name}.metal")
                set(_out_metallib "${_output_dir}/${_variant_name}.metallib")
                set(_metal_entry "${ARG_ENTRY_POINT}")
                if (_metal_entry STREQUAL "main")
                    set(_metal_entry "main_0")
                endif()
                # slangc keeps the file of an identical result, and Ninja then skips the library:
                # remove both, so the library is rebuilt or, after an error, absent.
                add_custom_command(
                    OUTPUT "${_out_metal}"
                    COMMAND "${CMAKE_COMMAND}" -E rm -f "${_out_metal}" "${_out_metallib}"
                    COMMAND "${AURORE_SLANGC_EXECUTABLE}"
                        "${_src_abs}"
                        -target metal
                        -DAURORE_METAL
                        -warnings-disable 40100
                        -entry "${ARG_ENTRY_POINT}"
                        -matrix-layout-row-major
                        -I "${_src_dir}"
                        ${_defines}
                        -depfile "${_out_metal}.d"
                        -reflection-json "${_out_metal}.json"
                        -o "${_out_metal}"
                    DEPENDS "${_src_abs}"
                    DEPFILE "${_out_metal}.d"
                    BYPRODUCTS "${_out_metal}.json"
                    COMMENT "slangc: ${_src_name} -> ${_variant_name}.metal"
                    VERBATIM
                )
                add_custom_command(
                    OUTPUT "${_out_metallib}"
                    COMMAND "${CMAKE_COMMAND}" -E rm -f "${_out_metallib}"
                    COMMAND ${_aurore_metal} "${_out_metal}" -o "${_out_metallib}"
                    DEPENDS "${_out_metal}" "${_aurore_metal_version_file}"
                    COMMENT "metal: ${_variant_name}.metal -> ${_variant_name}.metallib"
                    VERBATIM
                )
                list(APPEND _all_outputs "${_out_metallib}")
                string(CONCAT _metal_format
                    ", \"metallib\": {\"code\": \"${_variant_name}.metallib\", "
                    "\"reflection\": \"${_variant_name}.metal.json\", \"entry\": \"${_metal_entry}\"}")
            endif()
            string(CONCAT _entry
                "    {\"name\": \"${_logical_name}\", \"defines\": {${_manifest_defines}}, "
                "\"stage\": \"${_stage}\", \"entry\": \"${ARG_ENTRY_POINT}\", \"formats\": "
                "{\"spirv\": {\"code\": \"${_variant_name}.spv\", "
                "\"reflection\": \"${_variant_name}.json\"}${_metal_format}}}")
            list(APPEND _manifest_entries "${_entry}")
        endforeach()
    endforeach()

    list(JOIN _manifest_entries ",\n" _manifest_entries)
    file(CONFIGURE OUTPUT "${_output_dir}/manifest.json" @ONLY CONTENT
        "{\n  \"version\": 1,\n  \"shaders\": [\n${_manifest_entries}\n  ]\n}\n")

    add_custom_target(${TARGET_NAME}_shaders ALL DEPENDS ${_all_outputs})

    if (TARGET ${TARGET_NAME})
        add_dependencies(${TARGET_NAME} ${TARGET_NAME}_shaders)
    endif()
endfunction()
