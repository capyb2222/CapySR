#pragma once

namespace http {
class Server;
}
namespace net {
class Gateway;
}

namespace sdk {
void registerAdminRoutes(http::Server& server, net::Gateway& gateway);
}
