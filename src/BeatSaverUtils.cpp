#include <stdexcept>
#include <web-utils/shared/WebUtils.hpp>

#include "BeatSaverUtils.hpp"
#include "Utils.hpp"
#include "Log.hpp"

namespace SpotifySearch {

BeatSaverUtils& BeatSaverUtils::getInstance() {
    static BeatSaverUtils beatSaverUtils;
    return beatSaverUtils;
}

void BeatSaverUtils::init() {
    std::scoped_lock lock(mutex_);
    if (!previewDownloadUrlPrefix_.empty()) {
        return;
    }
    try {
        previewDownloadUrlPrefix_ = getPreviewDownloadUrl();
    } catch (const std::exception& exception) {
        SpotifySearch::Log.warn("Failed to initialize BeatSaver preview CDN URL: {}", exception.what());
    }
}

std::string BeatSaverUtils::getMP3PreviewDownloadUrl(const std::string& songHash) {
    std::scoped_lock lock(mutex_);
    if (previewDownloadUrlPrefix_.empty()) {
        try {
            previewDownloadUrlPrefix_ = getPreviewDownloadUrl();
        } catch (const std::exception& exception) {
            SpotifySearch::Log.warn("Failed to resolve BeatSaver preview CDN URL, falling back to default CDN: {}", exception.what());
            return std::format("{}/{}.mp3", DEFAULT_CDN_URL, songHash);
        }
    }
    return std::format("{}/{}.mp3", previewDownloadUrlPrefix_, songHash);
}

std::string BeatSaverUtils::getPreviewDownloadUrl() {
    // Arbitrary map ID
    static const std::string MAP_ID{"4a5a2"};
    const auto response = Get<WebUtils::JsonResponse>(WebUtils::URLOptions(std::format("{}/maps/id/{}", BeatSaverUtils::BASE_API_URL, MAP_ID)));
    const auto& data = response.responseData;
    if (!response.IsSuccessful() || !data) {
        if (data) {
            throw std::runtime_error(std::format("API Error! code = {} data = {}", response.httpCode, Utils::jsonDocumentToString(*data)));
        }
        throw std::runtime_error(std::format("API Error: {}", response.httpCode));
    }
    const rapidjson::Document& document = *data;
    if (!document.IsObject() || !document.HasMember("versions") || !document["versions"].IsArray() || document["versions"].Empty()) {
        throw std::runtime_error("API Error: missing versions array in BeatSaver response");
    }
    const auto& firstVersion = document["versions"].GetArray()[0];
    if (!firstVersion.IsObject() || !firstVersion.HasMember("previewURL") || !firstVersion["previewURL"].IsString()) {
        throw std::runtime_error("API Error: missing previewURL in BeatSaver response");
    }
    const std::string previewURL = firstVersion["previewURL"].GetString();
    const auto lastSlash = previewURL.find_last_of('/');
    if (lastSlash == std::string::npos || lastSlash == 0) {
        throw std::runtime_error(std::format("API Error: invalid previewURL '{}'", previewURL));
    }
    return previewURL.substr(0, lastSlash);
}

}
