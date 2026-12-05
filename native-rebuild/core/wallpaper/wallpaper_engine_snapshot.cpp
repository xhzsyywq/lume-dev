#include "core/wallpaper/wallpaper_engine_snapshot.h"

namespace lume::wallpaper::engine {

nlohmann::json ItemRecord(const Item& item) {
    // thumbnail points at the cached preview once the session has copied it; url
    // stays empty because switching goes through the engine's command line, so this
    // page never loads engine media itself.
    return {{"id", item.id},
            {"title", item.title},
            {"kind", ProjectTypeName(item.type)},
            {"thumbnail", item.thumbnailUrl},
            {"url", ""},
            {"bytes", item.sizeBytes},
            {"playable", item.playable}};
}

nlohmann::json ExternalSources(const Scan& localProjects, const Scan& workshop) {
    const auto items = [](const Scan& scan) {
        nlohmann::json list = nlohmann::json::array();
        for (const auto& item : scan.items) list.push_back(ItemRecord(item));
        return list;
    };
    return {{"weLocal", items(localProjects)}, {"weWorkshop", items(workshop)}};
}

}  // namespace lume::wallpaper::engine
