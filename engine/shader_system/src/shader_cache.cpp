#include <aurore/shader_system/shader_cache.hpp>

#include <algorithm>

namespace aurore::shader_system {

bool operator==(const CacheKey& lhs, const CacheKey& rhs) {
    return lhs.source_path == rhs.source_path && lhs.defines_suffix == rhs.defines_suffix &&
           lhs.content_hash == rhs.content_hash && lhs.compiler_flags == rhs.compiler_flags;
}

namespace {

bool same_variant(const CacheKey& a, const CacheKey& b) {
    return a.source_path == b.source_path && a.defines_suffix == b.defines_suffix;
}

} // namespace

bool is_stale(const CacheKey& cached, const CacheKey& current) {
    return cached.content_hash != current.content_hash ||
           cached.compiler_flags != current.compiler_flags;
}

const CompiledShader* ShaderCache::find(const CacheKey& key) const {
    const auto it = std::ranges::find_if(
        entries_, [&](const Entry& entry) { return same_variant(entry.key, key); });
    if (it == entries_.end()) {
        return nullptr;
    }
    if (is_stale(it->key, key)) {
        return nullptr;
    }
    return &it->compiled;
}

void ShaderCache::insert(CacheKey key, CompiledShader compiled) {
    const auto it = std::ranges::find_if(
        entries_, [&](const Entry& entry) { return same_variant(entry.key, key); });
    if (it != entries_.end()) {
        it->key = std::move(key);
        it->compiled = std::move(compiled);
        return;
    }
    entries_.push_back(Entry{.key = std::move(key), .compiled = std::move(compiled)});
}

} // namespace aurore::shader_system
