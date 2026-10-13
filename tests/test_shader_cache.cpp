#include <aurore/shader_system/shader_cache.hpp>

#include <catch2/catch_test_macros.hpp>

using namespace aurore::shader_system;

namespace {

CompiledShader make_dummy_shader(std::uint32_t marker) {
    CompiledShader shader;
    shader.stage = ShaderStage::Fragment;
    shader.entry_point = "main";
    shader.spirv = {marker};
    return shader;
}

} // namespace

TEST_CASE("is_stale is false when content_hash and compiler_flags are unchanged",
          "[shader_system][shader_cache]") {
    const CacheKey cached{.source_path = "shaders/tri.frag.slang",
                          .defines_suffix = "",
                          .content_hash = "hash-a",
                          .compiler_flags = "flags-a"};
    const CacheKey current{.source_path = "shaders/tri.frag.slang",
                           .defines_suffix = "",
                           .content_hash = "hash-a",
                           .compiler_flags = "flags-a"};

    CHECK_FALSE(is_stale(cached, current));
}

TEST_CASE("is_stale is true when content_hash changed", "[shader_system][shader_cache]") {
    const CacheKey cached{.source_path = "shaders/tri.frag.slang",
                          .defines_suffix = "",
                          .content_hash = "hash-a",
                          .compiler_flags = "flags-a"};
    CacheKey current = cached;
    current.content_hash = "hash-b";

    CHECK(is_stale(cached, current));
}

TEST_CASE("is_stale is true when compiler_flags changed", "[shader_system][shader_cache]") {
    const CacheKey cached{.source_path = "shaders/tri.frag.slang",
                          .defines_suffix = "",
                          .content_hash = "hash-a",
                          .compiler_flags = "flags-a"};
    CacheKey current = cached;
    current.compiler_flags = "flags-b";

    CHECK(is_stale(cached, current));
}

TEST_CASE("ShaderCache::find misses when nothing has been inserted",
          "[shader_system][shader_cache]") {
    const ShaderCache cache;
    const CacheKey key{.source_path = "a.slang",
                       .defines_suffix = "",
                       .content_hash = "h1",
                       .compiler_flags = "f1"};

    CHECK(cache.find(key) == nullptr);
}

TEST_CASE("ShaderCache::find hits after insert with an identical key",
          "[shader_system][shader_cache]") {
    ShaderCache cache;
    const CacheKey key{.source_path = "a.slang",
                       .defines_suffix = "",
                       .content_hash = "h1",
                       .compiler_flags = "f1"};
    cache.insert(key, make_dummy_shader(42));

    const CompiledShader* found = cache.find(key);
    REQUIRE(found != nullptr);
    CHECK(found->spirv == std::vector<std::uint32_t>{42});
}

TEST_CASE("ShaderCache::find misses (not hits stale) when content_hash changed since insertion",
          "[shader_system][shader_cache]") {
    ShaderCache cache;
    const CacheKey inserted{.source_path = "a.slang",
                            .defines_suffix = "",
                            .content_hash = "h1",
                            .compiler_flags = "f1"};
    cache.insert(inserted, make_dummy_shader(1));

    CacheKey edited = inserted;
    edited.content_hash = "h2";

    CHECK(cache.find(edited) == nullptr);
}

TEST_CASE("ShaderCache treats different defines_suffix as a different variant",
          "[shader_system][shader_cache]") {
    ShaderCache cache;
    const CacheKey key_no_flag{.source_path = "a.slang",
                               .defines_suffix = "",
                               .content_hash = "h1",
                               .compiler_flags = "f1"};
    const CacheKey key_with_flag{.source_path = "a.slang",
                                 .defines_suffix = "USE_ALPHA_TEST=1",
                                 .content_hash = "h1",
                                 .compiler_flags = "f1"};

    cache.insert(key_no_flag, make_dummy_shader(1));

    // Same source, same hash/flags, but a different permutation - must
    // be a separate cache entry (a distinct compiled artifact), not the
    // same one.
    CHECK(cache.find(key_with_flag) == nullptr);

    cache.insert(key_with_flag, make_dummy_shader(2));
    REQUIRE(cache.find(key_no_flag) != nullptr);
    REQUIRE(cache.find(key_with_flag) != nullptr);
    CHECK(cache.find(key_no_flag)->spirv == std::vector<std::uint32_t>{1});
    CHECK(cache.find(key_with_flag)->spirv == std::vector<std::uint32_t>{2});
}

TEST_CASE("ShaderCache::insert replaces the existing entry for the same variant",
          "[shader_system][shader_cache]") {
    ShaderCache cache;
    const CacheKey key{.source_path = "a.slang",
                       .defines_suffix = "",
                       .content_hash = "h1",
                       .compiler_flags = "f1"};
    cache.insert(key, make_dummy_shader(1));

    CacheKey updated = key;
    updated.content_hash = "h2";
    cache.insert(updated, make_dummy_shader(2));

    // Old key no longer resolves (content_hash mismatch); new key does,
    // and there is exactly one entry for this variant (not two).
    CHECK(cache.find(key) == nullptr);
    REQUIRE(cache.find(updated) != nullptr);
    CHECK(cache.find(updated)->spirv == std::vector<std::uint32_t>{2});
}
