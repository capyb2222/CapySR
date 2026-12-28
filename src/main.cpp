#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#endif

#include "core/config.h"
#include "core/crash.h"
#include "core/files.h"
#include "core/logger.h"
#include "core/util.h"
#include "data/challenge_horiz.h"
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
std::atomic<bool> g_stopped{false};

void onSignal(int) { g_running = false; }

void watchStdin() {
    std::thread([] {
        std::string line;
        while (std::getline(std::cin, line)) {
            if (line == "stop" || line == "quit") {
                g_running = false;
                return;
            }
        }
    }).detach();
}

#ifdef _WIN32
BOOL WINAPI onConsoleClose(DWORD event) {
    if (event != CTRL_CLOSE_EVENT && event != CTRL_LOGOFF_EVENT && event != CTRL_SHUTDOWN_EVENT) {
        return FALSE;
    }
    g_running = false;
    for (int waited = 0; !g_stopped && waited < 4500; waited += 50) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return TRUE;
}
#endif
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
    bool color = config.log.color && std::getenv("NO_COLOR") == nullptr;
    logging::init(logging::parseLevel(config.log.level), color, config.log.file);
    crash::install("logs");

    logging::info("capysr", "CapySR starting ({})", config.serverName);
    if (!root.empty()) logging::debug("capysr", "working directory: {}", root);

    data::Tables::get().load(config.paths.dataSources);
    data::Tables::get().loadTechniques(config.paths.techniques);
    data::GridFight::get().load(config.paths.dataSources);
    data::ChallengeHoriz::get().load(config.paths.dataSources);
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
#ifdef _WIN32
    SetConsoleCtrlHandler(onConsoleClose, TRUE);
#endif
    watchStdin();
    while (g_running) std::this_thread::sleep_for(std::chrono::milliseconds(200));

    logging::info("capysr", "shutting down");
    gateway.stop();
    web.stop();
    files::flush();
    logging::shutdown();
    g_stopped = true;
    return 0;
}
