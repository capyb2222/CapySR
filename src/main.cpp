#include <atomic>
#include <chrono>
#include <csignal>
#include <string>
#include <thread>

#include "core/config.h"
#include "core/crash.h"
#include "core/files.h"
#include "core/logger.h"
#include "core/util.h"
#include "data/excel.h"
#include "data/grid_fight.h"
#include "data/scene_res.h"
#include "game/handlers.h"
#include "game/srtools.h"
#include "http/http_server.h"
#include "net/gateway.h"
#include "sdk/admin.h"
#include "sdk/routes.h"

namespace {
std::atomic<bool> g_running{true};

void onSignal(int) { g_running = false; }
}

int main(int argc, char** argv) {
    std::string configPath = "config/config.json";
    bool explicitConfig = false;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if ((arg == "-c" || arg == "--config") && i + 1 < argc) {
            configPath = argv[++i];
            explicitConfig = true;
        }
    }

    std::string root;
    if (!explicitConfig) {
        root = util::findRootDir(configPath);
        if (!root.empty()) util::setCurrentDir(root);
    }

    auto& config = core::Config::get();
    config.load(configPath);
    logging::init(logging::parseLevel(config.log.level), config.log.color, config.log.file);
    crash::install("logs");

    logging::info("capysr", "CapySR starting ({})", config.serverName);
    if (!root.empty()) logging::debug("capysr", "working directory: {}", root);

    data::Tables::get().load(config.paths.dataSources);
    data::Tables::get().loadTechniques(config.paths.techniques);
    data::GridFight::get().load(config.paths.dataSources);
    data::SceneRes::get().load(config.paths.sceneRes);
    data::SceneRes::get().loadAnchors(config.paths.anchors);
    data::SceneRes::get().loadSections(config.paths.sections);
    game::SrTools::instance().loadFromDisk();
    game::registerAllHandlers();

    if (!data::Tables::get().loaded() || !data::SceneRes::get().loaded()) {
        logging::error("capysr", "{} missing",
                       !data::Tables::get().loaded() ? "game tables" : "scene dump");
    }

    net::Gateway gateway;

    http::Server web;
    sdk::registerRoutes(web);
    sdk::registerAdminRoutes(web, gateway);
    if (!web.start(config.http.bind, config.http.port)) return 1;
    if (!gateway.start(config.game.bind, config.game.port)) return 1;

    std::string http = std::format("http://{}:{}", config.http.publicHost, config.http.port);
    logging::banner(
        "capysr", config.serverName + " is ready",
        {{"dispatch", http},
         {"game", std::format("{}:{} udp/kcp", config.game.publicHost, config.game.port)},
         {"unstick", http + "/unstick  (black screen?)"},
         {"log", std::format("{} at {}", config.log.file.empty() ? "console only" : config.log.file,
                             config.log.level)}});

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    while (g_running) std::this_thread::sleep_for(std::chrono::milliseconds(200));

    logging::info("capysr", "shutting down");
    gateway.stop();
    web.stop();
    files::flush();
    logging::shutdown();
    return 0;
}
