#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/logger.h"
#include "net/packet.h"
#include "net/session.h"

namespace net {
using HandlerFn = std::function<void(Session&, const Packet&)>;
using UpdateFn = std::function<void(Session&)>;

class Handlers {
public:
    static Handlers& get();

    void add(uint16_t cmdId, HandlerFn fn);
    void addEmpty(uint16_t reqId);
    void addAlias(uint16_t reqId, uint16_t rspId);
    void muteLog(uint16_t cmdId);
    void onUpdate(UpdateFn fn) { updates_.push_back(std::move(fn)); }

    const HandlerFn* find(uint16_t cmdId) const;
    bool isEmptyReply(uint16_t cmdId) const;
    uint16_t aliasFor(uint16_t reqId) const;
    bool muted(uint16_t cmdId) const;
    const std::vector<UpdateFn>& updates() const { return updates_; }
    size_t count() const { return handlers_.size(); }
    size_t emptyCount() const { return empties_.size(); }

private:
    std::unordered_map<uint16_t, HandlerFn> handlers_;
    std::unordered_set<uint16_t> empties_;
    std::unordered_map<uint16_t, uint16_t> aliases_;
    std::unordered_set<uint16_t> muted_;
    std::vector<UpdateFn> updates_;
};

template <class Req, class Fn>
void on(uint16_t cmdId, Fn fn) {
    Handlers::get().add(cmdId, [fn, cmdId](Session& session, const Packet& packet) {
        Req req;
        if (!req.parse(reinterpret_cast<const uint8_t*>(packet.body.data()), packet.body.size())) {
            logging::warn("net", "malformed {}", Req::kName);
            return;
        }
        fn(session, req);
    });
}

inline void onRaw(uint16_t cmdId, HandlerFn fn) { Handlers::get().add(cmdId, std::move(fn)); }

template <class Rsp>
void onFilled(uint16_t reqId, uint16_t rspId, int depth = 2) {
    Handlers::get().add(reqId, [rspId, depth](Session& session, const Packet&) {
        Rsp rsp;
        rsp.fill(depth);
        session.sendRaw(rspId, rsp.serialize());
    });
}

inline void onSilent(uint16_t reqId) {
    Handlers::get().add(reqId, [](Session&, const Packet&) {});
}
}
