#pragma once

#include "config-utils/shared/config-utils.hpp"

namespace SpotifySearch {

// Stores the ID and version of our mod, and is sent to
// the modloader upon startup
static modloader::ModInfo modInfo{MOD_ID, VERSION, 0};

struct SearchFilter {
    std::string difficulty;
};

DECLARE_CONFIG(ModConfig) {
    CONFIG_VALUE(Filter, SearchFilter, "filter", SearchFilter{"Normal"});
    CONFIG_VALUE(RequirePassword, bool, "requirePassword", false);
};

std::filesystem::path getDataDirectory();

bool isSecureAuthenticationTokenRequired();

void setIsSecureAuthenticationTokenRequired(bool value);

}
