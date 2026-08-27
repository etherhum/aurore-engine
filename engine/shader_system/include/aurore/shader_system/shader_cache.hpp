#pragma once

#include <aurore/shader_system/compiled_shader.hpp>

#include <optional>
#include <string>
#include <vector>

namespace aurore::shader_system {

// Identifies one compiled shader artifact for caching purposes (used by
// the Debug-only hot-reload path, T008 - the normal build-time path
// relies on CMake/Ninja's own dependency tracking instead, see
// plan.md's "Caching" section).
//
// `source_path` + `defines_suffix` (see PermutationCombination::suffix())
// together identify *which* shader variant this is; `content_hash` +
// `compiler_flags` identify *what it was compiled from* and are what
// staleness is judged on. This module never computes `content_hash`
// itself (no file I/O here, by design - see tasks.md T007) - callers
// (e.g. the hot-reload watcher) are responsible for hashing the actual
// `.slang` source (and its transitively imported modules) and passing
// the result in.
struct CacheKey {
    std::string source_path;
    std::string defines_suffix;
    std::string content_hash;
    std::string compiler_flags;
};

[[nodiscard]] bool operator==(const CacheKey& lhs, const CacheKey& rhs);

// True if `current` identifies the same shader variant as `cached`
// (same source_path + defines_suffix) but was produced from different
// inputs (different content_hash and/or compiler_flags) - i.e. the
// cached artifact is stale and must be recompiled. False if they are
// for different shader variants entirely (in which case "stale" is not
// a meaningful question - see ShaderCache::find, which treats that case
// as a cache miss, not staleness).
[[nodiscard]] bool is_stale(const CacheKey& cached, const CacheKey& current);

// A small in-memory cache of compiled shader variants, keyed by
// (source_path, defines_suffix), invalidated by (content_hash,
// compiler_flags) per is_stale() above. Linear-scan implementation:
// intentionally simple, since the number of live shader variants during
// a single Debug session's hot-reload loop is always small (a handful
// of shaders, each with at most a few permutations - see plan.md).
class ShaderCache {
public:
    // Returns the cached CompiledShader for a key identifying the same
    // shader variant as `key` (source_path + defines_suffix) whose
    // stored CacheKey is not stale relative to `key`. Returns nullptr on
    // a miss (no entry for that variant at all) or on a stale hit
    // (entry exists but is_stale() is true) - callers cannot distinguish
    // the two from this call alone, which is intentional: both cases
    // mean "you must (re)compile."
    [[nodiscard]] const CompiledShader* find(const CacheKey& key) const;

    // Inserts or replaces the cache entry for `key`'s shader variant
    // (source_path + defines_suffix) - if an entry already exists for
    // that variant (stale or not), it is replaced.
    void insert(CacheKey key, CompiledShader compiled);

private:
    struct Entry {
        CacheKey key;
        CompiledShader compiled;
    };

    std::vector<Entry> entries_;
};

} // namespace aurore::shader_system
