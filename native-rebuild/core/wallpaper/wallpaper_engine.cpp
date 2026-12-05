#include "core/wallpaper/wallpaper_engine.h"

#include "vendor/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace lume::wallpaper::engine {
namespace {

namespace fs = std::filesystem;
using Json = nlohmann::json;

// A project.json is metadata only; 256 KB is far above any real one, so a larger
// file is malformed rather than something to load.
constexpr std::uintmax_t kMaxProjectJsonBytes = 256u * 1024u;
constexpr const char* kProjectError = "WALLPAPER_ENGINE_PROJECT";
constexpr const char* kRootError = "WALLPAPER_ENGINE_ROOT";

const char* const kVideoExtensions[] = {".mp4", ".webm", ".mov", ".m4v", ".mkv", ".avi"};
const char* const kImageExtensions[] = {".jpg", ".jpeg", ".png", ".webp", ".gif", ".bmp", ".avif"};

std::string Lower(std::string value) {
    for (auto& character : value)
        character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    return value;
}

bool ExtensionSupported(const std::string& extension) {
    const auto lowered = Lower(extension);
    for (const auto* candidate : kVideoExtensions)
        if (lowered == candidate) return true;
    for (const auto* candidate : kImageExtensions)
        if (lowered == candidate) return true;
    return false;
}

// project.json points at its own payload with a relative name. Anything with a
// drive, a root separator or a ".." segment is refused before it can resolve
// outside the project folder: the engine library is shared with Steam.
bool SafeRelativeName(const std::string& name) {
    if (name.empty() || name.size() > 240 || name.find('\0') != std::string::npos) return false;
    if (name.front() == '/' || name.front() == '\\') return false;
    if (name.size() > 1 && name[1] == ':') return false;
    std::size_t start = 0;
    while (start <= name.size()) {
        auto end = name.find_first_of("/\\", start);
        if (end == std::string::npos) end = name.size();
        const auto segment = name.substr(start, end - start);
        if (segment == ".." || segment == ".") return false;
        if (end == name.size()) break;
        start = end + 1;
    }
    return true;
}

bool ReadText(const fs::path& path, std::string& text) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error || size == 0 || size > kMaxProjectJsonBytes) return false;
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    text.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    return !text.empty();
}

// Resolves a project-relative name only when it stays inside the folder and is a
// regular file. Returns an empty path otherwise.
std::string ResolveInside(const fs::path& folder, const std::string& name, bool mediaOnly) {
    if (!SafeRelativeName(name)) return {};
    std::error_code error;
    const auto candidate = folder / fs::u8path(name);
    if (!fs::is_regular_file(candidate, error)) return {};
    if (mediaOnly && !ExtensionSupported(candidate.extension().u8string())) return {};
    return candidate.u8string();
}

bool ReadProject(const fs::path& folder, Item& item) {
    std::string text;
    if (!ReadText(folder / "project.json", text)) return false;
    const auto json = Json::parse(text, nullptr, false);
    if (json.is_discarded() || !json.is_object()) return false;

    const auto title = json.value("title", std::string{});
    if (title.empty() || title.size() > 512) return false;
    item.title = title;
    item.type = ParseProjectType(json.value("type", std::string{}));
    item.projectPath = (folder / "project.json").u8string();

    // "file" is the payload: the video for Video projects, scene.json or
    // index.html for the types we cannot open ourselves.
    const auto mediaName = json.value("file", std::string{});
    item.mediaPath = ResolveInside(folder, mediaName, true);
    if (!item.mediaPath.empty()) {
        std::error_code error;
        const auto size = fs::file_size(fs::u8path(item.mediaPath), error);
        item.sizeBytes = error ? 0 : static_cast<std::uint64_t>(size);
    }
    item.playable = !item.mediaPath.empty();

    // The author-supplied preview is a finished render, so it beats anything we
    // could sample from the payload ourselves.
    const auto previewName = json.value("preview", std::string{});
    item.previewPath = ResolveInside(folder, previewName, false);
    if (item.previewPath.empty()) {
        for (const char* candidate : {"preview.jpg", "preview.png", "preview.gif"}) {
            std::error_code error;
            const auto path = folder / candidate;
            if (fs::is_regular_file(path, error)) {
                item.previewPath = path.u8string();
                break;
            }
        }
    }
    return true;
}

Scan ScanFolder(const std::string& root, bool workshop, std::size_t limit) {
    Scan scan;
    if (root.empty()) {
        scan.error = kRootError;
        return scan;
    }
    std::error_code error;
    const auto base = fs::u8path(root);
    if (!fs::is_directory(base, error)) {
        scan.error = kRootError;
        return scan;
    }
    // Steam libraries live on other drives and may be indexed by the search
    // service; skip those rather than failing the whole scan on one entry.
    for (fs::directory_iterator entry(base, fs::directory_options::skip_permission_denied, error), end;
         !error && entry != end; entry.increment(error)) {
        if (scan.items.size() >= limit) break;
        std::error_code entryError;
        if (!entry->is_directory(entryError)) {
            ++scan.skipped;
            continue;
        }
        Item item;
        if (!ReadProject(entry->path(), item)) {
            ++scan.skipped;
            if (scan.error.empty()) scan.error = kProjectError;
            continue;
        }
        item.id = SafeId(entry->path().filename().u8string());
        item.workshop = workshop;
        scan.items.push_back(std::move(item));
    }
    std::sort(scan.items.begin(), scan.items.end(),
              [](const Item& left, const Item& right) { return left.id < right.id; });
    return scan;
}

}  // namespace

ProjectType ParseProjectType(const std::string& value) {
    // Workshop projects are hand-written: "Scene" and " video " both occur in the
    // wild, and a case-sensitive compare would file them under Unknown.
    std::string normalised;
    normalised.reserve(value.size());
    for (const char character : value) {
        const auto code = static_cast<unsigned char>(character);
        if (code == ' ' || code == '\t' || code == '\r' || code == '\n') continue;
        normalised.push_back(static_cast<char>(std::tolower(code)));
    }
    if (normalised == "video") return ProjectType::Video;
    if (normalised == "scene") return ProjectType::Scene;
    if (normalised == "web") return ProjectType::Web;
    if (normalised == "application") return ProjectType::Application;
    return ProjectType::Unknown;
}

std::size_t CachePreviews(const std::string& directory, Scan& scan) {
    if (directory.empty() || scan.items.empty()) return 0;
    std::error_code error;
    const auto target = fs::u8path(directory);
    fs::create_directories(target, error);
    if (error || !fs::is_directory(target)) return 0;
    std::size_t cached = 0;
    for (auto& item : scan.items) {
        if (item.previewPath.empty()) continue;
        const auto source = fs::u8path(item.previewPath);
        const auto extension = source.extension().u8string();
        if (extension.empty() || extension.size() > 8) continue;
        std::error_code sourceError;
        const auto sourceSize = fs::file_size(source, sourceError);
        if (sourceError) continue;
        const auto file = target / fs::u8path(item.id + extension);
        std::error_code cachedError;
        const auto cachedSize = fs::file_size(file, cachedError);
        if (cachedError || cachedSize != sourceSize)
            fs::copy_file(source, file, fs::copy_options::overwrite_existing, cachedError);
        std::error_code verifyError;
        if (!fs::is_regular_file(file, verifyError)) continue;
        // CopyFileW carries the source attributes over; a read-only preview would
        // make our own cache folder undeletable later.
        std::error_code permissionError;
        fs::permissions(file, fs::perms::owner_write, fs::perm_options::add, permissionError);
        item.thumbnailUrl = "https://lume-we.local/" + item.id + extension;
        ++cached;
    }
    return cached;
}

std::string SafeId(const std::string& folderName) {
    const auto usable = [](const std::string& value) {
        if (value.empty() || value.size() > 96) return false;
        if (value == "." || value == ".." || value.back() == '.') return false;
        for (const char character : value) {
            const auto code = static_cast<unsigned char>(character);
            if (!(std::isalnum(code) || character == '_' || character == '-' || character == '.'))
                return false;
        }
        auto base = Lower(value.substr(0, value.find('.')));
        if (base == "con" || base == "prn" || base == "aux" || base == "nul") return false;
        if (base.size() == 4 && (base.rfind("com", 0) == 0 || base.rfind("lpt", 0) == 0) &&
            base[3] >= '1' && base[3] <= '9')
            return false;
        return true;
    };
    if (usable(folderName)) return folderName;
    // FNV-1a: stable across runs and cheap, which is all this id needs. A collision
    // between two differently named local projects would only merge two cards; it
    // never touches a file, because apply goes through the project path, not the id.
    std::uint32_t hash = 2166136261u;
    for (const char character : folderName) {
        hash ^= static_cast<unsigned char>(character);
        hash *= 16777619u;
    }
    char buffer[24]{};
    std::snprintf(buffer, sizeof(buffer), "local-%08x", static_cast<unsigned>(hash));
    return buffer;
}

const char* ProjectTypeName(ProjectType type) {
    switch (type) {
    case ProjectType::Video: return "video";
    case ProjectType::Scene: return "scene";
    case ProjectType::Web: return "web";
    case ProjectType::Application: return "application";
    case ProjectType::Unknown: break;
    }
    return "unknown";
}

std::vector<std::string> ParseLibraryFolders(const std::string& vdf) {
    std::vector<std::string> libraries;
    const std::size_t keyLength = std::string("\"path\"").size();
    std::size_t at = 0;
    while (at < vdf.size()) {
        const auto key = vdf.find("\"path\"", at);
        if (key == std::string::npos) break;
        auto cursor = key + keyLength;
        while (cursor < vdf.size() && (vdf[cursor] == ' ' || vdf[cursor] == '\t' ||
                                       vdf[cursor] == '\r' || vdf[cursor] == '\n'))
            ++cursor;
        if (cursor >= vdf.size() || vdf[cursor] != '"') {
            at = key + keyLength;
            continue;
        }
        ++cursor;
        std::string value;
        bool closed = false;
        while (cursor < vdf.size()) {
            const char character = vdf[cursor++];
            if (character == '\\' && cursor < vdf.size()) {
                value.push_back(vdf[cursor++]);
                continue;
            }
            if (character == '"') {
                closed = true;
                break;
            }
            value.push_back(character);
        }
        if (!closed) break;
        if (!value.empty() && std::find(libraries.begin(), libraries.end(), value) == libraries.end() &&
            value.size() <= 1024)
            libraries.push_back(std::move(value));
        at = cursor;
    }
    return libraries;
}

std::string FindEngineInstallation(const std::string& libraryRoot) {
    if (libraryRoot.empty() || libraryRoot.size() > 1024) return {};
    std::error_code error;
    const auto installation =
        fs::u8path(libraryRoot) / "steamapps" / "common" / "wallpaper_engine";
    if (!fs::is_directory(installation, error)) return {};
    // The presence of a project folder alone is not enough: an interrupted
    // uninstall leaves it behind, so require the executable the CLI drives.
    for (const char* executable : {"wallpaper64.exe", "wallpaper32.exe"}) {
        if (fs::is_regular_file(installation / executable, error)) return installation.u8string();
    }
    return {};
}

std::vector<std::string> OpenWallpaperArguments(const std::string& projectPath, unsigned monitor) {
    return {"-control", "openWallpaper", "-file", projectPath, "-monitor", std::to_string(monitor)};
}

std::vector<std::string> StopWallpaperArguments() {
    return {"-control", "stop"};
}

Scan ScanWorkshop(const std::string& contentRoot, std::size_t limit) {
    return ScanFolder(contentRoot, true, limit);
}

Scan ScanLocalProjects(const std::string& projectsRoot, std::size_t limit) {
    return ScanFolder(projectsRoot, false, limit);
}

}  // namespace lume::wallpaper::engine
