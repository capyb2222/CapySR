#pragma once

#include "http/http_server.h"

namespace sdk {
void registerRoutes(http::Server& server);

std::string lastClientVersion();
}
