#include "Configuration.hpp"

namespace SpotifySearch {

std::filesystem::path getDataDirectory() {
    static const std::string dataDirectoryString = get_data_dir(modInfo);
    static const std::filesystem::path dataDirectory {dataDirectoryString};
    if (!std::filesystem::exists(dataDirectory)) {
        std::filesystem::create_directory(dataDirectory);
    }
    return dataDirectory;
}

bool isSecureAuthenticationTokenRequired() {
    return getModConfig().RequirePassword.GetValue();
}

void setIsSecureAuthenticationTokenRequired(const bool value) {
    getModConfig().RequirePassword.SetValue(value);
}

}
