#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Indexing the Wallpaper Engine installation on this machine.
//
// Lume does not render Wallpaper Engine projects: the engine itself does, and
// Lume only asks it to switch with "-control openWallpaper". This header is the
// read-only side of that arrangement: find the installation, walk the workshop
// and local project folders, and report what each project actually is so the
// page can label it honestly.
//
// Nothing here writes to a Steam library. Registry probing lives in the platform
// layer; this file only parses text and reads plain files, so it stays testable
// without Windows APIs.

namespace lume::wallpaper::engine {

// "type" from project.json. Only Video (and plain images) can be handed to mpv;
// Scene packages need the engine's own renderer and Web needs a browser surface.
enum class ProjectType { Video, Scene, Web, Application, Unknown };

struct Item {
    std::string id;           // workshop id, or the local project folder name
    std::string title;
    ProjectType type = ProjectType::Unknown;
    std::string projectPath;  // absolute path of project.json
    std::string mediaPath;    // absolute path of the file "file" points at, empty for scene/web
    std::string previewPath;  // absolute path of preview.jpg/gif/png when present
    std::uint64_t sizeBytes = 0;
    // True only when the project resolves to a media file our own player can open.
    // Scene and Web projects stay listed with playable = false instead of hidden.
    bool playable = false;
    bool workshop = false;
    // https://lume-we.local/<file> once the preview has been cached; empty when the
    // project carries no preview.
    std::string thumbnailUrl;
};

// Folder names become page ids, and the bridge only accepts [A-Za-z0-9_.-]; a
// local project called "原神壁纸" therefore gets a stable hashed id instead of
// being dropped as an invalid record.
std::string SafeId(const std::string& folderName);

struct Scan {
    std::vector<Item> items;
    // First failure reason, empty when every folder was either indexed or skipped
    // for a benign reason (no project.json, not a directory).
    std::string error;
    std::size_t skipped = 0;
};

ProjectType ParseProjectType(const std::string& value);
const char* ProjectTypeName(ProjectType type);

// steamapps/libraryfolders.vdf -> absolute Steam library roots, de-duplicated in
// file order. Every library carries its own "path" key.
std::vector<std::string> ParseLibraryFolders(const std::string& vdf);

// Returns <library>/steamapps/common/wallpaper_engine when that folder carries a
// usable executable, otherwise an empty string.
std::string FindEngineInstallation(const std::string& libraryRoot);

// One level below <steamapps>/workshop/content/431960.
Scan ScanWorkshop(const std::string& contentRoot, std::size_t limit = 20000);

// One level below <wallpaper_engine>/projects/myprojects.
Scan ScanLocalProjects(const std::string& projectsRoot, std::size_t limit = 20000);

// Copies each project's preview into `directory` and fills Item::thumbnailUrl with
// https://lume-we.local/<id><ext>. The page cannot read a Steam library, so the
// previews must live under a folder Lume maps itself. Copies are skipped when the
// cached file already matches the source size. Returns how many previews resolved.
std::size_t CachePreviews(const std::string& directory, Scan& scan);

// The engine's documented command line. Switching is the engine's job: Lume only
// tells it which project to open on which monitor.
std::vector<std::string> OpenWallpaperArguments(const std::string& projectPath, unsigned monitor);
std::vector<std::string> StopWallpaperArguments();

}  // namespace lume::wallpaper::engine
