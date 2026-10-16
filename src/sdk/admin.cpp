#include "sdk/admin.h"

#include <cstdlib>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "core/logger.h"
#include "game/rescue.h"
#include "http/http_server.h"
#include "net/gateway.h"
#include "net/session.h"

using json = nlohmann::json;

namespace sdk {
void registerAdminRoutes(http::Server& server, net::Gateway& gateway) {
    server.any("/unstick", [&gateway](const http::Request& req, http::Response& res) {
        uint32_t entryId = 0;
        std::string wanted = req.queryValue("entry");
        if (!wanted.empty()) entryId = std::strtoul(wanted.c_str(), nullptr, 10);

        json out;
        out["sessions"] = json::array();
        for (const std::shared_ptr<net::Session>& session : gateway.sessions()) {
            if (session == nullptr) continue;
            out["sessions"].push_back(
                session->locked([&] { return game::rescue::unstick(*session, entryId); }));
        }
        if (out["sessions"].empty() && entryId != 0) {
            out["message"] = game::rescue::relocate(entryId);
        } else if (out["sessions"].empty()) {
            logging::warn("rescue", "no client connected");
            out["message"] = "no client connected";
        } else {
            out["message"] = "ok";
        }
        res.json(out.dump());
    });
}
}
