#include "HMUI/FlowCoordinator.hpp"
#include "HMUI/ViewController.hpp"
#include "System/Linq/Enumerable.hpp"
#include "UnityEngine/Resources.hpp"
#include "bsml/shared/BSML.hpp"
#include "bsml/shared/BSML/ViewControllers/HotReloadViewController.hpp"
#include "bsml/shared/Helpers/getters.hpp"
#include "scotland2/shared/modloader.h"
#include <bsml/shared/Helpers/creation.hpp>

#include "Configuration.hpp"
#include "Log.hpp"
#include "Spotify/SpotifyClient.hpp"
#include "UI/FlowCoordinators/SpotifySearchFlowCoordinator.hpp"
#include "UI/ViewControllers/SettingsViewController.hpp"
#include "main.hpp"

#include "_config.hpp"

using SpotifySearch::UI::FlowCoordinators::SpotifySearchFlowCoordinator;
using namespace SpotifySearch;

// Called at the early stages of game loading
MOD_EXTERN_FUNC void setup(CModInfo* info) noexcept {
    *info = modInfo.to_c();

    try {
        std::filesystem::rename("/sdcard/ModData/com.beatgames.beatsaber/logs2/spotify-search.log", "/sdcard/ModData/com.beatgames.beatsaber/logs2/spotify-search.1.log");
    } catch (const std::filesystem::filesystem_error& error) {
        SpotifySearch::Log.info("Failed to rotate log: {}", error.what());
    }

    // Initialize logging. This enables saving logs to disk.
    Paper::Logger::RegisterFileContextId("spotify-search");

    SpotifySearch::Log.info("Version: {}", info->version);

    // Capture fatal logs from logcat to get crash stacks
    std::thread([]() {
        SpotifySearch::Log.info("Logcat thread started");

        const char* command = "logcat *:F";

        std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(command, "r"), pclose);
        if (!pipe) {
            SpotifySearch::Log.info("Logcat thread failed!");
            return;
        }

        char buffer[512];
        while (fgets(buffer, sizeof(buffer), pipe.get()) != nullptr) {
            const std::string line(buffer);
            SpotifySearch::Log.info("[LOGCAT] {}", line);
        }
        SpotifySearch::Log.info("Logcat thread stopped!");
    }).detach();

    // Migrate pre-3.0 config: if the stored config is missing the "requirePassword" key, the user just updated to
    // this version. By default this should be enabled, but if they already have an unencrypted token stored, let's
    // just set it to false to keep it in sync.
    // We must inspect the raw file BEFORE initializing the new config system, since Init() re-saves the file with
    // the default value for any missing key.
    const std::string configPath = get_config_path(modInfo);
    const bool hasRequirePassword = fileexists(configPath) && readfile(configPath).contains("requirePassword");

    // Initialize the config system (loads an existing config file, or creates and saves a default one).
    getModConfig().Init(modInfo);

    if (!hasRequirePassword) {
        SpotifySearch::Log.warn("Config was missing key: requirePassword");
        bool authenticated = false;
        if (!SpotifySearch::spotifyClient) {
            SpotifySearch::spotifyClient = std::make_shared<spotify::Client>();
            try {
                SpotifySearch::spotifyClient->login(spotify::Client::getAuthTokenPath());
                if (SpotifySearch::spotifyClient->isAuthenticated()) {
                    SpotifySearch::Log.info("User is already authenticated. Setting requirePassword = false");
                    authenticated = true;
                }
            } catch (const std::exception& exception) {
                SpotifySearch::Log.warn("Failed to authenticate: {}", exception.what());
            }
        }

        if (!authenticated) {
            SpotifySearch::Log.info("Could not authenticate. Setting requirePassword = true");
        }

        // If the user already has an unencrypted token stored, keep it working by not
        // requiring a PIN. Otherwise default to requiring one.
        getModConfig().RequirePassword.SetValue(!authenticated);
    }
}

MAKE_HOOK_MATCH(
    onDismissFlowCoordinator,
    &HMUI::FlowCoordinator::DismissFlowCoordinator,
    void,
    HMUI::FlowCoordinator* self,
    HMUI::FlowCoordinator* flowCoordinator,
    HMUI::ViewController::AnimationDirection animationDirection,
    System::Action* finishedCallback,
    bool immediately) {
    SpotifySearch::Log.info(
        "onDismissFlowController: return = {} self = {} ({}) fc = {} ({})",
        SpotifySearch::returnToSpotifySearch,
        static_cast<void*>(self),
        self->get_gameObject()->get_name(),
        static_cast<void*>(flowCoordinator),
        flowCoordinator->get_gameObject()->get_name());

    // Call the original function
    onDismissFlowCoordinator(self, flowCoordinator, animationDirection, finishedCallback, true);

    // Return to the Spotify Search flow coordinator
    if (SpotifySearch::returnToSpotifySearch) {
        auto currentFlowCoordinator = BSML::Helpers::GetMainFlowCoordinator()->YoungestChildFlowCoordinatorOrSelf();
        UnityW<SpotifySearch::UI::FlowCoordinators::SpotifySearchFlowCoordinator> spotifySearchFlowCoordinator = UnityEngine::Resources::FindObjectsOfTypeAll<SpotifySearch::UI::FlowCoordinators::SpotifySearchFlowCoordinator*>().front_or_default();
        if (spotifySearchFlowCoordinator) {
            currentFlowCoordinator->PresentFlowCoordinator(spotifySearchFlowCoordinator, nullptr, HMUI::ViewController::AnimationDirection::Horizontal, true, false);
        }
    }
};

void SpotifySearch::openSpotifySearchFlowCoordinator() {
    // Create the main flow coordinator
    if (!SpotifySearch::spotifySearchFlowCoordinator_) {
        SpotifySearch::spotifySearchFlowCoordinator_ = BSML::Helpers::CreateFlowCoordinator<SpotifySearch::UI::FlowCoordinators::SpotifySearchFlowCoordinator*>();
    }

    HMUI::FlowCoordinator* parentFlow = BSML::Helpers::GetMainFlowCoordinator()->YoungestChildFlowCoordinatorOrSelf();

    if (parentFlow) {
        parentFlow->PresentFlowCoordinator(SpotifySearch::spotifySearchFlowCoordinator_.ptr(), nullptr, HMUI::ViewController::AnimationDirection::Horizontal, false, false);
    }
}

// Called later on in the game loading - a good time to install function hooks
MOD_EXTERN_FUNC void late_load() noexcept {
    i2c::functions::initialize();

    // make sure this is after i2c::functions::initialize()
    BSML::Init();

    // Register custom types
    custom_types::Register::AutoRegister();

    // Register main menu button
    BSML::Register::RegisterMenuButton("Spotify Search", "Search your Spotify songs", []() {
        SpotifySearch::Log.info("Menu button clicked");
        SpotifySearch::openSpotifySearchFlowCoordinator();
    });

    // Register settings page
    BSML::Register::RegisterSettingsMenu<SpotifySearch::UI::ViewControllers::SettingsViewController*>("Spotify Search", false);

    // Install hooks
    INSTALL_HOOK(SpotifySearch::Log, onDismissFlowCoordinator);

    // Initialize the Spotify client
    if (!SpotifySearch::spotifyClient) {
        SpotifySearch::spotifyClient = std::make_shared<spotify::Client>();
        try {
            SpotifySearch::spotifyClient->login(spotify::Client::getAuthTokenPath());
        } catch (const std::exception& exception) {
            SpotifySearch::Log.warn("Failed to authenticate: {}", exception.what());
        }
    }

    // BeatSaverUtils resolves its regional CDN URL lazily on first preview request
    // so offline startups never block or terminate inside noexcept late_load().
}
