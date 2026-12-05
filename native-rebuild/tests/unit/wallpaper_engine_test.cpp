#include "core/wallpaper/wallpaper_engine.h"
#include "core/wallpaper/wallpaper_engine_snapshot.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
namespace fs = std::filesystem;
using lume::wallpaper::engine::Item;
using lume::wallpaper::engine::ProjectType;
using lume::wallpaper::engine::Scan;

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
    if (!out) throw std::runtime_error(("short write: " + path.u8string()).c_str());
}

// Some sandboxes deny writes below the user's %TEMP% for child processes but keep
// the build tree writable, so fall back to the working directory when that happens.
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
    if (error || !fs::is_directory(root))
        throw std::runtime_error("no writable scratch directory for fixtures");
    return root;
}

const Item* Find(const Scan& scan, const std::string& id) {
    for (const auto& item : scan.items)
        if (item.id == id) return &item;
    return nullptr;
}

void ProjectTypes() {
    using lume::wallpaper::engine::ParseProjectType;
    using lume::wallpaper::engine::ProjectTypeName;
    Expect(ParseProjectType("video") == ProjectType::Video, "video type");
    Expect(ParseProjectType("scene") == ProjectType::Scene, "scene type");
    Expect(ParseProjectType("web") == ProjectType::Web, "web type");
    Expect(ParseProjectType("application") == ProjectType::Application, "application type");
    Expect(ParseProjectType("") == ProjectType::Unknown, "empty type");
    Expect(ParseProjectType("Wallpaper") == ProjectType::Unknown, "unknown type");
    // Real workshop projects ship "Scene" and padded values; both must resolve.
    Expect(ParseProjectType("Scene") == ProjectType::Scene, "capitalised scene type");
    Expect(ParseProjectType("VIDEO") == ProjectType::Video, "uppercase video type");
    Expect(ParseProjectType(" video ") == ProjectType::Video, "padded video type");
    Expect(ParseProjectType("\tWeb\n") == ProjectType::Web, "whitespace around web type");
    Expect(std::string(ProjectTypeName(ProjectType::Scene)) == "scene", "scene name");
}

void LibraryFolders() {
    using lume::wallpaper::engine::ParseLibraryFolders;
    const std::string vdf =
        "\"libraryfolders\"\n{\n"
        "\t\"0\"\n\t{\n"
        "\t\t\"path\"\t\t\"C:\\\\Program Files (x86)\\\\Steam\"\n"
        "\t\t\"label\"\t\t\"\"\n"
        "\t\t\"contentid\"\t\t\"0\"\n"
        "\t}\n"
        "\t\"1\"\n\t{\n"
        "\t\t\"path\"\t\t\"E:\\\\SteamLibrary\"\n"
        "\t}\n"
        "\t\"2\"\n\t{\n"
        "\t\t\"path\"\t\t\"E:\\\\SteamLibrary\"\n"
        "\t}\n"
        "}\n";
    const auto libraries = ParseLibraryFolders(vdf);
    Expect(libraries.size() == 2, "two unique libraries");
    Expect(libraries[0] == "C:\\Program Files (x86)\\Steam", "first library unescaped");
    Expect(libraries[1] == "E:\\SteamLibrary", "second library unescaped");
    Expect(ParseLibraryFolders("").empty(), "empty vdf");
    Expect(ParseLibraryFolders("\"path\" \"unterminated").empty(), "unterminated value is dropped");
}

void Installation() {
    using lume::wallpaper::engine::FindEngineInstallation;
    const auto root = Scratch("lume-we-install");
    WriteFile(root / "steamapps" / "common" / "wallpaper_engine" / "wallpaper64.exe", "MZ");
    Expect(!FindEngineInstallation(root.u8string()).empty(), "installation detected");
    Expect(FindEngineInstallation("").empty(), "empty root rejected");
    Expect(FindEngineInstallation((root / "missing").u8string()).empty(), "missing library rejected");
    // A folder without the executable is an interrupted install, not an engine.
    const auto broken = root / "second";
    std::error_code error;
    fs::create_directories(broken / "steamapps" / "common" / "wallpaper_engine" / "projects", error);
    Expect(FindEngineInstallation(broken.u8string()).empty(), "folder without executable rejected");
    fs::remove_all(root, error);
}

void WorkshopScan() {
    using lume::wallpaper::engine::ScanWorkshop;
    const auto root = Scratch("lume-we-scan");
    const auto content = root / "431960";

    WriteFile(content / "1111" / "forest.mp4", "0123456789");
    WriteFile(content / "1111" / "preview.jpg", "jpeg");
    WriteFile(content / "1111" / "project.json",
        R"({"title":"Forest","type":"video","file":"forest.mp4","preview":"preview.jpg"})");

    WriteFile(content / "2222" / "scene.pkg", "PKGV0001");
    WriteFile(content / "2222" / "project.json",
        R"({"title":"Pixel Town","type":"scene","file":"scene.json"})");

    WriteFile(content / "3333" / "index.html", "<html></html>");
    WriteFile(content / "3333" / "preview.gif", "gif");
    WriteFile(content / "3333" / "project.json",
        R"({"title":"Cyber","type":"web","file":"index.html"})");

    // No project.json at all: counted as skipped, never as a failure.
    WriteFile(content / "4444" / "notes.txt", "x");

    // A payload that tries to leave its folder must not resolve.
    WriteFile(root / "escape.mp4", "outside");
    WriteFile(content / "5555" / "project.json",
        R"({"title":"Escape","type":"video","file":"../escape.mp4"})");

    // Malformed metadata is reported once and skipped.
    WriteFile(content / "6666" / "project.json", "{not json");

    Scan scan = ScanWorkshop(content.u8string());
    Expect(scan.items.size() == 4, "four indexed projects");
    Expect(scan.skipped == 2, "unreadable folders counted as skipped");
    Expect(!scan.error.empty(), "first failure recorded");

    const auto* forest = Find(scan, "1111");
    Expect(forest != nullptr, "video project indexed");
    Expect(forest->title == "Forest", "title read");
    Expect(forest->type == ProjectType::Video, "type read");
    Expect(forest->playable, "video project is playable");
    Expect(forest->sizeBytes == 10, "payload size measured");
    Expect(forest->workshop, "workshop flag set");
    Expect(!forest->previewPath.empty(), "declared preview resolved");

    const auto* scene = Find(scan, "2222");
    Expect(scene != nullptr, "scene project indexed");
    Expect(scene->type == ProjectType::Scene, "scene type read");
    Expect(!scene->playable, "scene project is not playable by our player");
    Expect(scene->mediaPath.empty(), "scene.json is not a media payload");

    const auto* web = Find(scan, "3333");
    Expect(web != nullptr, "web project indexed");
    Expect(!web->playable, "web project is not playable by our player");
    Expect(!web->previewPath.empty(), "fallback preview found");

    const auto* escape = Find(scan, "5555");
    Expect(escape != nullptr, "traversal project still indexed");
    Expect(escape->mediaPath.empty(), "payload outside the project is refused");
    Expect(!escape->playable, "refused payload is not playable");

    Expect(Find(scan, "4444") == nullptr, "folder without project.json is not indexed");

    // The limit stops the walk instead of loading everything.
    const Scan limited = ScanWorkshop(content.u8string(), 2);
    Expect(limited.items.size() == 2, "limit honoured");

    Expect(ScanWorkshop("").error == "WALLPAPER_ENGINE_ROOT", "empty root reported");
    Expect(ScanWorkshop((root / "missing").u8string()).error == "WALLPAPER_ENGINE_ROOT",
        "missing root reported");

    std::error_code error;
    fs::remove_all(root, error);
}

void LocalProjects() {
    using lume::wallpaper::engine::ScanLocalProjects;
    const auto root = Scratch("lume-we-local");
    WriteFile(root / "my-rain" / "rain.webm", "0123");
    WriteFile(root / "my-rain" / "project.json",
        R"({"title":"My Rain","type":"video","file":"rain.webm"})");
    const Scan scan = ScanLocalProjects(root.u8string());
    Expect(scan.items.size() == 1, "one local project");
    Expect(scan.items[0].id == "my-rain", "folder name becomes the id");
    Expect(!scan.items[0].workshop, "local project is not a workshop item");
    Expect(scan.items[0].sizeBytes == 4, "local payload size measured");
    std::error_code error;
    fs::remove_all(root, error);
}

// The published shape is a bridge contract: ui/bridge.js rejects the whole state
// message when a field is added, missing or renamed here.
void SnapshotShape() {
    using lume::wallpaper::engine::ExternalSources;
    using lume::wallpaper::engine::Scan;
    Scan workshop;
    workshop.items.push_back(Item{"1111", "Forest", ProjectType::Video, "", "forest.mp4", "", 10, true, true,
        "https://lume-we.local/1111.jpg"});
    workshop.items.push_back(Item{"2222", "Pixel Town", ProjectType::Scene, "", "", "", 0, false, true, ""});

    const auto json = ExternalSources(Scan{}, workshop);
    Expect(json.contains("weLocal") && json.contains("weWorkshop"), "both groups published");
    Expect(json["weLocal"].is_array() && json["weLocal"].empty(), "local group is an empty array");
    Expect(json["weWorkshop"].size() == 2, "two workshop records");
    const auto& video = json["weWorkshop"][0];
    Expect(video.size() == 7, "exactly seven fields per record");
    Expect(video["id"] == "1111" && video["title"] == "Forest", "identity fields copied");
    Expect(video["kind"] == "video", "video keeps its kind");
    Expect(video["thumbnail"] == "https://lume-we.local/1111.jpg", "cached preview url copied");
    Expect(video["url"] == "", "no media url until apply is wired");
    Expect(json["weWorkshop"][1]["thumbnail"] == "", "project without a preview keeps an empty thumbnail");
    Expect(video["bytes"] == 10 && video["playable"] == true, "size and playability copied");
    Expect(json["weWorkshop"][1]["kind"] == "scene", "scene keeps its own kind");
    Expect(json["weWorkshop"][1]["playable"] == false, "scene is not playable here");
}

// Folder names become page ids, and bridge.js only accepts [A-Za-z0-9_.-]. A
// Chinese project name must be hashed instead of producing a record the page drops.
void SafeIds() {
    using lume::wallpaper::engine::SafeId;
    Expect(SafeId("123456789") == "123456789", "workshop id unchanged");
    Expect(SafeId("my-rain") == "my-rain", "plain folder name unchanged");
    const auto hashed = SafeId("原神壁纸");
    Expect(hashed.rfind("local-", 0) == 0, "non-ascii name is hashed");
    Expect(hashed.size() == 14, "hashed id has a fixed width");
    for (const char character : hashed)
        Expect(std::isalnum(static_cast<unsigned char>(character)) || character == '-' ||
            character == '_' || character == '.', "hashed id stays in the bridge alphabet");
    Expect(SafeId("原神壁纸") == hashed, "hashed id is stable");
    Expect(SafeId("另一张") != hashed, "different names hash differently");
    Expect(SafeId("CON") != "CON", "device name is hashed");
    Expect(SafeId("com1") != "com1", "device name com1 is hashed");
    Expect(SafeId("..") != "..", "dot segment is hashed");
    Expect(SafeId(std::string(120, 'a')).rfind("local-", 0) == 0, "over-long name is hashed");
}

// Previews must leave the Steam folder: the page only ever loads lume-we.local.
void PreviewCache() {
    using lume::wallpaper::engine::CachePreviews;
    using lume::wallpaper::engine::ScanWorkshop;
    const auto root = Scratch("lume-we-preview");
    const auto content = root / "431960";
    WriteFile(content / "1111" / "forest.mp4", "0123456789");
    WriteFile(content / "1111" / "preview.jpg", "jpeg-bytes");
    WriteFile(content / "1111" / "project.json",
        R"({"title":"Forest","type":"video","file":"forest.mp4","preview":"preview.jpg"})");
    WriteFile(content / "2222" / "project.json", R"({"title":"No preview","type":"video"})");

    Scan scan = ScanWorkshop(content.u8string());
    const auto cache = root / "we-thumbs";
    Expect(CachePreviews(cache.u8string(), scan) == 1, "one preview cached");
    const auto cachePath = cache / "1111.jpg";
    Expect(std::filesystem::is_regular_file(cachePath), "preview copied next to the library");
    Expect(scan.items[0].thumbnailUrl == "https://lume-we.local/1111.jpg", "thumbnail url points at the host");
    Expect(scan.items[1].thumbnailUrl.empty(), "project without a preview keeps an empty url");

    // A second pass reuses the cached file instead of rewriting it.
    const auto before = std::filesystem::last_write_time(cachePath);
    Scan again = ScanWorkshop(content.u8string());
    Expect(CachePreviews(cache.u8string(), again) == 1, "second pass still resolves the preview");
    Expect(std::filesystem::last_write_time(cachePath) == before, "unchanged preview is not copied again");
    Expect(CachePreviews("", again) == 0, "empty cache directory is refused");

    std::error_code error;
    std::filesystem::remove_all(root, error);
}

}  // namespace

int main() {
    try {
        ProjectTypes();
        SafeIds();
        LibraryFolders();
        Installation();
        WorkshopScan();
        LocalProjects();
        PreviewCache();
        SnapshotShape();
        std::cout << "wallpaper_engine_test: OK\n";
        return 0;
    } catch (const std::exception& failure) {
        std::cerr << "wallpaper_engine_test: FAILED: " << failure.what() << "\n";
        return 1;
    }
}
