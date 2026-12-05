#include "platform/windows/wallpaper_engine_locator.h"

#include "core/wallpaper/wallpaper_engine.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace lume::platform::windows {
namespace {

namespace fs = std::filesystem;

std::string Utf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (bytes <= 1) return {};
    std::string result(static_cast<std::size_t>(bytes), '\0');
    if (WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, result.data(), bytes, nullptr, nullptr) != bytes)
        return {};
    result.pop_back();  // the conversion includes the terminating NUL
    return result;
}

std::string ReadRegistryString(HKEY hive, const wchar_t* subkey, const wchar_t* value) {
    DWORD bytes = 0;
    if (RegGetValueW(hive, subkey, value, RRF_RT_REG_SZ, nullptr, nullptr, &bytes) != ERROR_SUCCESS ||
        bytes < sizeof(wchar_t))
        return {};
    std::wstring buffer(bytes / sizeof(wchar_t), L'\0');
    if (RegGetValueW(hive, subkey, value, RRF_RT_REG_SZ, nullptr, buffer.data(), &bytes) != ERROR_SUCCESS)
        return {};
    buffer.resize(bytes / sizeof(wchar_t));
    while (!buffer.empty() && buffer.back() == L'\0') buffer.pop_back();
    return Utf8(buffer);
}

// Steam writes forward slashes in some keys and backslashes in others; every path
// we hand out must be comparable, so normalise once here.
std::string Normalized(std::string path) {
    std::replace(path.begin(), path.end(), '/', '\\');
    while (path.size() > 3 && (path.back() == '\\' || path.back() == '/')) path.pop_back();
    return path;
}

bool SamePath(const std::string& left, const std::string& right) {
    if (left.size() != right.size()) return false;
    for (std::size_t index = 0; index < left.size(); ++index) {
        const auto a = static_cast<unsigned char>(left[index]);
        const auto b = static_cast<unsigned char>(right[index]);
        if (std::tolower(a) != std::tolower(b)) return false;
    }
    return true;
}

void AddUnique(std::vector<std::string>& roots, const std::string& candidate) {
    if (candidate.empty()) return;
    for (const auto& existing : roots)
        if (SamePath(existing, candidate)) return;
    roots.push_back(candidate);
}

bool ReadTextFile(const fs::path& path, std::string& text) {
    std::error_code error;
    if (!fs::is_regular_file(path, error)) return false;
    const auto size = fs::file_size(path, error);
    if (error || size == 0 || size > 4u * 1024u * 1024u) return false;
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    text.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    return !text.empty();
}

}  // namespace

std::string SteamRootFromRegistry() {
    std::string root = ReadRegistryString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath");
    if (root.empty())
        root = ReadRegistryString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath");
    if (root.empty())
        root = ReadRegistryString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath");
    return Normalized(root);
}

std::vector<std::string> SteamLibraryRoots(const std::string& steamRoot) {
    std::vector<std::string> roots;
    const auto root = Normalized(steamRoot);
    if (root.empty()) return roots;
    AddUnique(roots, root);
    std::string vdf;
    if (!ReadTextFile(fs::u8path(root) / "steamapps" / "libraryfolders.vdf", vdf)) return roots;
    for (auto& library : lume::wallpaper::engine::ParseLibraryFolders(vdf))
        AddUnique(roots, Normalized(library));
    return roots;
}

std::vector<std::string> WorkshopRoots(const std::vector<std::string>& libraries) {
    std::vector<std::string> roots;
    for (const auto& library : libraries) {
        std::error_code error;
        const auto content = fs::u8path(library) / "steamapps" / "workshop" / "content" / "431960";
        if (fs::is_directory(content, error)) AddUnique(roots, content.u8string());
    }
    return roots;
}

WallpaperEnginePaths DiscoverWallpaperEngineFrom(const std::vector<std::string>& libraries) {
    WallpaperEnginePaths paths;
    for (const auto& library : libraries) {
        const auto installation = lume::wallpaper::engine::FindEngineInstallation(library);
        if (installation.empty()) continue;
        paths.installation = installation;
        for (const char* executable : {"wallpaper64.exe", "wallpaper32.exe"}) {
            std::error_code error;
            const auto candidate = fs::u8path(installation) / executable;
            if (fs::is_regular_file(candidate, error)) {
                paths.executable = candidate.u8string();
                break;
            }
        }
        paths.localProjects = (fs::u8path(installation) / "projects" / "myprojects").u8string();
        // <library>\steamapps\common\wallpaper_engine -> <library>
        const auto libraryRoot = fs::u8path(installation).parent_path().parent_path().parent_path();
        paths.workshop = (libraryRoot / "steamapps" / "workshop" / "content" / "431960").u8string();
        break;
    }
    return paths;
}

WallpaperEnginePaths DiscoverWallpaperEngine() {
    return DiscoverWallpaperEngineFrom(SteamLibraryRoots(SteamRootFromRegistry()));
}

}  // namespace lume::platform::windows
