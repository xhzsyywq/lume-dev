#pragma once

#include <string>
#include <vector>

// Locating the Wallpaper Engine installation through Steam.
//
// Steam records its root in the registry, and every additional library in
// steamapps\libraryfolders.vdf. The engine may live in any of them, and the
// workshop content follows the library that holds the installation. Only the
// platform layer touches the registry; everything below it is plain file work in
// core/wallpaper/wallpaper_engine.h.

namespace lume::platform::windows {

struct WallpaperEnginePaths {
    std::string installation;   // <library>\steamapps\common\wallpaper_engine, empty when absent
    std::string executable;     // wallpaper64.exe preferred, then wallpaper32.exe
    std::string localProjects;  // <installation>\projects\myprojects
    std::string workshop;       // <library>\steamapps\workshop\content\431960
};

// HKCU\Software\Valve\Steam\SteamPath, then the machine-wide InstallPath values.
// Returns an empty string when Steam was never installed; a moved install with a
// stale registry value is left for the caller to override manually.
std::string SteamRootFromRegistry();

// The Steam root itself first, then every "path" from libraryfolders.vdf,
// normalised to backslashes and de-duplicated case-insensitively.
std::vector<std::string> SteamLibraryRoots(const std::string& steamRoot);

// Every library that actually carries workshop content for app 431960.
std::vector<std::string> WorkshopRoots(const std::vector<std::string>& libraries);

// First library that holds a usable installation wins; later ones are ignored.
WallpaperEnginePaths DiscoverWallpaperEngineFrom(const std::vector<std::string>& libraries);

// Registry probe plus discovery; returns empty paths when Steam or the engine is absent.
WallpaperEnginePaths DiscoverWallpaperEngine();

}  // namespace lume::platform::windows
