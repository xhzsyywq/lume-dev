#include "platform/windows/wallpaper_engine_locator.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;
using lume::platform::windows::DiscoverWallpaperEngineFrom;
using lume::platform::windows::SteamLibraryRoots;
using lume::platform::windows::SteamRootFromRegistry;
using lume::platform::windows::WallpaperEnginePaths;
using lume::platform::windows::WorkshopRoots;

void Expect(bool value, const char* why) {
    if (!value) throw std::runtime_error(why);
}

void WriteFile(const fs::path& path, const std::string& bytes) {
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    if (!fs::is_directory(path.parent_path()))
        throw std::runtime_error(("cannot create fixture folder: " + path.parent_path().u8string()).c_str());
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error(("cannot write fixture file: " + path.u8string()).c_str());
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

// Renders a Windows path as a vdf string value: every separator doubled.
std::string Escaped(const std::string& path) {
    std::string out;
    for (const char character : path) {
        if (character == '\\') out += "\\\\";
        else out += character;
    }
    return out;
}

// The sandbox denies %TEMP% writes to child processes; fall back to the build tree.
fs::path Scratch(const std::string& tag) {
    const auto stamp = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    std::error_code error;
    auto root = fs::temp_directory_path(error) / (tag + "-" + stamp);
    if (!error) {
        fs::create_directories(root, error);
        if (!error && fs::is_directory(root)) return root;
    }
    error.clear();
    root = fs::current_path(error) / (tag + "-" + stamp);
    fs::create_directories(root, error);
    if (error || !fs::is_directory(root)) throw std::runtime_error("no writable scratch directory");
    return root;
}

fs::path Engine(const fs::path& library) {
    return library / "steamapps" / "common" / "wallpaper_engine";
}

void LibraryFolders() {
    const auto root = Scratch("lume-we-locator");
    const auto primary = root / "primary";
    const auto secondary = root / "secondary";
    WriteFile(Engine(primary) / "wallpaper64.exe", "MZ");
    WriteFile(Engine(secondary) / "wallpaper32.exe", "MZ");
    const std::string vdf =
        "\"libraryfolders\"\n{\n"
        "\t\"0\"\n\t{\n\t\t\"path\"\t\t\"" + Escaped(primary.u8string()) + "\"\n\t}\n"
        "\t\"1\"\n\t{\n\t\t\"path\"\t\t\"" + Escaped(secondary.u8string()) + "\"\n\t}\n"
        "\t\"2\"\n\t{\n\t\t\"path\"\t\t\"" + Escaped(primary.u8string()) + "\"\n\t}\n"
        "}\n";
    WriteFile(primary / "steamapps" / "libraryfolders.vdf", vdf);

    const auto roots = SteamLibraryRoots(primary.u8string());
    Expect(roots.size() == 2, "steam root plus one extra library, duplicate collapsed");
    Expect(roots[0] == primary.u8string(), "steam root stays first");
    Expect(roots[1] == secondary.u8string(), "extra library parsed from vdf");

    // Without libraryfolders.vdf only the root is known.
    const auto bare = Scratch("lume-we-bare");
    const auto bareRoots = SteamLibraryRoots(bare.u8string());
    Expect(bareRoots.size() == 1 && bareRoots[0] == bare.u8string(), "missing vdf yields the root only");
    Expect(SteamLibraryRoots("").empty(), "empty root yields nothing");

    std::error_code error;
    fs::remove_all(bare, error);
    fs::remove_all(root, error);
}

void Discovery() {
    const auto root = Scratch("lume-we-discovery");
    const auto primary = root / "primary";
    const auto secondary = root / "secondary";
    WriteFile(Engine(primary) / "wallpaper64.exe", "MZ");
    WriteFile(Engine(primary) / "wallpaper32.exe", "MZ");
    WriteFile(Engine(primary) / "projects" / "myprojects" / "demo" / "project.json", "{}");
    WriteFile(primary / "steamapps" / "workshop" / "content" / "431960" / "1111" / "project.json", "{}");
    WriteFile(Engine(secondary) / "wallpaper32.exe", "MZ");
    WriteFile(secondary / "steamapps" / "workshop" / "content" / "431960" / "2222" / "project.json", "{}");

    const std::vector<std::string> libraries = {primary.u8string(), secondary.u8string(),
                                                (root / "empty").u8string()};
    const WallpaperEnginePaths paths = DiscoverWallpaperEngineFrom(libraries);
    Expect(!paths.installation.empty(), "installation found in the first library that has one");
    Expect(paths.installation == Engine(primary).u8string(), "first usable library wins");
    // The 64-bit executable is preferred whenever both are present.
    Expect(paths.executable == (Engine(primary) / "wallpaper64.exe").u8string(), "64-bit executable preferred");
    Expect(paths.localProjects == (Engine(primary) / "projects" / "myprojects").u8string(),
        "local projects folder derived");
    Expect(paths.workshop == (primary / "steamapps" / "workshop" / "content" / "431960").u8string(),
        "workshop folder derived from the same library");

    const auto workshops = WorkshopRoots(libraries);
    Expect(workshops.size() == 2, "both libraries contribute workshop content");
    Expect(workshops[0] == (primary / "steamapps" / "workshop" / "content" / "431960").u8string(),
        "workshop order follows the library order");

    const auto none = DiscoverWallpaperEngineFrom({});
    Expect(none.installation.empty() && none.executable.empty() && none.localProjects.empty() &&
        none.workshop.empty(), "no libraries yields no paths");
    const auto withoutEngine = DiscoverWallpaperEngineFrom({(root / "empty").u8string()});
    Expect(withoutEngine.installation.empty(), "library without an engine yields no installation");
    Expect(WorkshopRoots({(root / "empty").u8string()}).empty(), "library without content yields no workshop root");

    std::error_code error;
    fs::remove_all(root, error);
}

void RegistryInvariant() {
    // Either Steam is installed and the value points at a real directory, or the
    // probe reports nothing. A stale path is acceptable: discovery then finds no
    // engine and the page degrades to the library Lume owns.
    const auto root = SteamRootFromRegistry();
    if (!root.empty()) {
        std::error_code error;
        if (!fs::is_directory(fs::u8path(root), error))
            std::cout << "wallpaper_engine_locator_test: note: stale Steam path " << root << "\n";
        Expect(root.find('/') == std::string::npos, "registry path is normalised to backslashes");
    }
}

}  // namespace

int main() {
    try {
        LibraryFolders();
        Discovery();
        RegistryInvariant();
        std::cout << "wallpaper_engine_locator_test: OK\n";
        return 0;
    } catch (const std::exception& failure) {
        std::cerr << "wallpaper_engine_locator_test: FAILED: " << failure.what() << "\n";
        return 1;
    }
}
