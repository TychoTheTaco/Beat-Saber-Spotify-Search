#include "UnityEngine/Texture2D.hpp"
#include "UnityEngine/Transform.hpp"
#include "bsml/shared/BSML-Lite/Creation/Image.hpp"

#include "SpriteCache.hpp"
#include "main.hpp"

using namespace SpotifySearch;

bool isSpriteValid(UnityW<UnityEngine::Sprite> sprite) {
    if (!sprite) {
        return false;
    }

    if (!UnityEngine::Object::IsNativeObjectAlive(sprite)) {
        return false;
    }

    // Even if the sprite itself is valid, the underlying texture might have been destroyed
    UnityW<UnityEngine::Texture2D> texture = sprite->get_texture();
    if (!texture) {
        return false;
    }
    if (!UnityEngine::Object::IsNativeObjectAlive(texture)) {
        return false;
    }

    return true;
}

// Best-effort size of the sprite's texture, in bytes. Our textures are uncompressed RGBA32,
// so the image data size is a good proxy for the GPU memory the texture occupies.
uint64_t getSpriteMemorySize(UnityW<UnityEngine::Sprite> sprite) {
    if (!sprite) {
        return 0;
    }
    // Note: non-const because the cordl-generated Texture2D accessors are not const-qualified.
    UnityW<UnityEngine::Texture2D> texture = sprite->get_texture();
    if (!texture) {
        return 0;
    }

    uint64_t size = texture->GetImageDataSize();
    if (size == 0) {
        // Fallback for textures that don't report their image data size: estimate RGBA32
        size = static_cast<uint64_t>(texture->get_width()) * static_cast<uint64_t>(texture->get_height()) * 4;
    }
    return size;
}

void SpriteCache::ensureSpriteContainerExists() {
    if (spriteContainer_) {
        return;
    }
    spriteContainer_ = UnityEngine::GameObject::New_ctor("SpotifySearchSpriteCacheKeeper");
    UnityEngine::Object::DontDestroyOnLoad(spriteContainer_);
}

SpriteCache::CacheEntry SpriteCache::createEntry(const std::string& key, UnityW<UnityEngine::Sprite> sprite) {
    ensureSpriteContainerExists();

    const std::string name = std::format("SpotifySearchSpriteKeeper-{}", key);
    UnityW<UnityEngine::GameObject> keeper = UnityEngine::GameObject::New_ctor(name.c_str());
    keeper->get_transform()->SetParent(spriteContainer_->get_transform());
    keeper->SetActive(false);

    UnityW<UnityEngine::UI::Image> image = keeper->AddComponent<UnityEngine::UI::Image*>();
    image->set_raycastTarget(false);
    image->set_sprite(sprite);

    CacheEntry entry;
    entry.sprite = sprite;
    entry.keeper = keeper;
    entry.memorySize = getSpriteMemorySize(sprite);
    entry.lastUsed = std::chrono::steady_clock::now();
    return entry;
}

void SpriteCache::evictEntry(const std::string& key) {
    const auto iterator = memoryCache_.find(key);
    if (iterator == memoryCache_.end()) {
        return;
    }
    UnityEngine::Object::Destroy(iterator->second.keeper);
    totalBytes_ -= iterator->second.memorySize;
    memoryCache_.erase(iterator);
    // The disk cache file is intentionally kept: reloading from disk is cheaper than re-downloading.
}

void SpriteCache::evictIfNeeded() {
    while (totalBytes_ > MAX_CACHE_BYTES || memoryCache_.size() >= MAX_CACHE_ENTRIES) {
        // Find the least recently used entry
        std::string oldestKey;
        bool found = false;
        std::chrono::steady_clock::time_point oldestTime {};
        for (const auto& [key, entry] : memoryCache_) {
            if (!found || entry.lastUsed < oldestTime) {
                oldestKey = key;
                oldestTime = entry.lastUsed;
                found = true;
            }
        }
        if (!found) {
            break;
        }

        SpotifySearch::Log.info("Sprite cache at limit ({} bytes, {} entries). Evicting key = {}", totalBytes_, memoryCache_.size(), oldestKey);
        evictEntry(oldestKey);
    }
}

UnityW<UnityEngine::Sprite> SpriteCache::get(const std::string_view key) {
    const std::string hashedKey = getKeyHash(key);

    // Check the memory cache
    if (const auto iterator = memoryCache_.find(hashedKey); iterator != memoryCache_.end()) {
        const UnityW<UnityEngine::Sprite> sprite = iterator->second.sprite;
        if (isSpriteValid(sprite)) {
            iterator->second.lastUsed = std::chrono::steady_clock::now();
            return sprite;
        }
        // Sprite is dead, remove the cache entry and release the managed reference
        SpotifySearch::Log.info("Removing dead sprite from cache. key = {}", hashedKey);
        evictEntry(hashedKey);
    }

    // Check disk cache
    const std::filesystem::path path = SpotifySearch::getDataDirectory() / "cache" / hashedKey;
    if (std::filesystem::exists(path)) {
        if (const UnityW<UnityEngine::Sprite> sprite = BSML::Lite::FileToSprite(path.string())) {
            const CacheEntry entry = createEntry(hashedKey, sprite);
            memoryCache_[hashedKey] = entry;
            totalBytes_ += entry.memorySize;
            evictIfNeeded();

            // In theory the entry we just added could have been evicted (a single sprite
            // larger than the whole budget), so re-check before returning.
            const auto inserted = memoryCache_.find(hashedKey);
            return inserted != memoryCache_.end() ? inserted->second.sprite : nullptr;
        }

        // The sprite was in the disk cache, but we failed to load it. The file is probably corrupted, so let's delete
        // it.
        SpotifySearch::Log.warn("Failed to load sprite from disk cache: {}. Removing it...", path.string());
        std::filesystem::remove(path);
    }

    return nullptr;
}

void SpriteCache::add(const std::string_view key, const UnityW<UnityEngine::Sprite> sprite) {
    if (!sprite) {
        return;
    }
    const std::string hashedKey = getKeyHash(key);

    // If this replaces an existing entry, evict the old one first
    const auto iterator = memoryCache_.find(hashedKey);
    if (iterator != memoryCache_.end()) {
        evictEntry(hashedKey);
    }

    const CacheEntry entry = createEntry(hashedKey, sprite);
    memoryCache_[hashedKey] = entry;
    totalBytes_ += entry.memorySize;
    evictIfNeeded();
}

void SpriteCache::addToDiskCache(const std::string& key, const std::vector<uint8_t>& data) {
    const std::string hashedKey = getKeyHash(key);
    const std::filesystem::path path = SpotifySearch::getDataDirectory() / "cache" / hashedKey;
    if (!std::filesystem::exists(path)) {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream outputFileStream(path, std::ios::binary);
        if (outputFileStream) {
            outputFileStream.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
            outputFileStream.close();
        } else {
            SpotifySearch::Log.warn("Failed to open file for writing: {}", path.string());
        }
    }
}

std::string SpriteCache::getKeyHash(const std::string_view key) {
    const std::size_t hash = std::hash<std::string_view>{}(key);
    return std::format("{:016x}", hash);
}
