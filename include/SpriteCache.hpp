#pragma once

#include <chrono>

#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Sprite.hpp"

namespace SpotifySearch {

class SpriteCache {

    public:

    // A cached sprite plus the GameObject that keeps it alive. The keeper holds a managed
    // reference to the sprite (via an Image component), which stops the C# GC from
    // collecting it while it is in the cache. C++ pointers alone are not GC roots.
    struct CacheEntry {
        UnityW<UnityEngine::Sprite> sprite;
        UnityW<UnityEngine::GameObject> keeper;
        // Approximate memory taken by the sprite's texture, in bytes. Used to enforce the cache budget.
        uint64_t memorySize = 0;
        // When the entry was last accessed. Used to evict the least recently used entries first.
        std::chrono::steady_clock::time_point lastUsed {};
    };

    UnityW<UnityEngine::Sprite> get(std::string_view key);

    void add(const std::string_view key, UnityW<UnityEngine::Sprite> sprite);
    void addToDiskCache(const std::string& key, const std::vector<uint8_t>& data);

    static SpriteCache& getInstance() {
        static SpriteCache spriteCache;
        return spriteCache;
    }

    private:

    // Maximum cache size in bytes. This is a best-effort limit, the actual size may exceed this value.
    static constexpr std::size_t MAX_CACHE_BYTES = 64 * 1024 * 1024; // 64 MiB
    // Maximum number of entries in the cache. This prevents unlimited growth of sprites with small or under-reported size.
    static constexpr std::size_t MAX_CACHE_ENTRIES = 512;

    void ensureSpriteContainerExists();

    CacheEntry createEntry(const std::string& key, UnityW<UnityEngine::Sprite> sprite);
    void evictEntry(const std::string& key);
    void evictIfNeeded();

    std::string getKeyHash(std::string_view key);

    std::unordered_map<std::string, CacheEntry> memoryCache_;
    std::size_t totalBytes_ = 0;
    UnityW<UnityEngine::GameObject> spriteContainer_;

};

}
