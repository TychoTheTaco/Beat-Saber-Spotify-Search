#pragma once

#include "beatsaber-hook/shared/hooking.hpp"
#include "beatsaber-hook/shared/safeptr.hpp"

#include "Spotify/SpotifyClient.hpp"
#include "UI/FlowCoordinators/SpotifySearchFlowCoordinator.hpp"

namespace SpotifySearch {

inline bool returnToSpotifySearch = false;

inline std::shared_ptr<spotify::Client> spotifyClient;

inline safe_ptr<SpotifySearch::UI::FlowCoordinators::SpotifySearchFlowCoordinator*> spotifySearchFlowCoordinator_;

void openSpotifySearchFlowCoordinator();

}
