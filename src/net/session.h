#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "net/packet.h"
#include "net/socket.h"

struct IKCPCB;

namespace game {
class Player;
}

namespace net {
class Gateway;

enum class SessionState { WaitingForToken, WaitingForLogin, Active, Closed };

inline bool isIdle(uint64_t now, uint64_t last, uint64_t timeoutMs) {
    return now > last && now - last > timeoutMs;
}

class Session {
public:
    Session(Gateway& gateway, uint32_t conv, uint32_t token, UdpAddress remote);
    ~Session();

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    uint32_t conv() const { return conv_; }
    uint32_t token() const { return token_; }
    const UdpAddress& remote() const { return remote_; }
    SessionState state() const { return state_; }
    void setState(SessionState s) { state_ = s; }
    game::Player* player() { return player_.get(); }
    void setPlayer(std::shared_ptr<game::Player> player) { player_ = std::move(player); }

    void onUdp(const char* data, size_t size);
    void update(uint32_t nowMs);
    bool expired(uint64_t nowMs) const;
    void close();

    void sendRaw(uint16_t cmdId, std::string_view body);
    void sendEmpty(uint16_t cmdId);
    void sendLater(uint16_t cmdId, std::string body, uint64_t atMs);
    void cancelLater(uint16_t cmdId);

    void dropOtherLogins(uint32_t uid);

    template <class Fn>
    decltype(auto) locked(Fn&& fn) {
        std::lock_guard lock(mutex_);
        return std::forward<Fn>(fn)();
    }

    template <class T>
    void send(uint16_t cmdId, const T& message) {
        sendRaw(cmdId, message.serialize());
    }

private:
    void flushOutbound();
    void flushEmptyReplies();
    static int kcpOutput(const char* buf, int len, IKCPCB* kcp, void* user);
    void dispatch(const Packet& packet);
    void handle(const Packet& packet);

    Gateway& gateway_;
    uint32_t conv_;
    uint32_t token_;
    UdpAddress remote_;
    IKCPCB* kcp_ = nullptr;
    SessionState state_ = SessionState::WaitingForToken;
    std::shared_ptr<game::Player> player_;
    std::recursive_mutex mutex_;
    std::vector<char> recvBuffer_;
    std::atomic<uint64_t> lastActivity_{0};
    std::vector<std::string> emptyReplies_;
    uint32_t emptyReplyCount_ = 0;
    uint64_t lastEmptyReplyMs_ = 0;
    struct Delayed {
        uint16_t cmdId;
        std::string body;
        uint64_t atMs;
    };
    std::vector<Delayed> delayed_;
    struct Reply {
        uint16_t cmdId = 0;
        std::string head;
    };
    Reply reply_;
};
}
