#pragma once

#include "core/wallpaper/wallpaper_engine.h"
#include "vendor/nlohmann/json.hpp"

// The shape of the engine index as the page receives it.
//
// It lives beside the scanner rather than inside the session so the exact payload
// can be produced, printed and asserted without starting a WebView. Every field
// here is part of the bridge contract in ui/bridge.js: adding one without updating
// that validator makes the host reject the whole state message.

namespace lume::wallpaper::engine {

nlohmann::json ItemRecord(const Item& item);

// {weLocal: [...], weWorkshop: [...]}
nlohmann::json ExternalSources(const Scan& localProjects, const Scan& workshop);

}  // namespace lume::wallpaper::engine
