#include "ControlPlaneClient.h"

#include "ConnIface.h"
#include "Journal.h"
#include "ParamStore.h"

#include <cube/Errors.h>

#include <sys/socket.h>

#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <string>
#include <utility>
#include <variant>

namespace cube::detail {

namespace {

constexpr std::size_t kRecvBufSize = 65536;

}  // namespace

ControlPlaneClient::ControlPlaneClient(std::unique_ptr<ConnIface> conn) noexcept
    : conn_(std::move(conn)) {}

WireResponse ControlPlaneClient::request(std::uint64_t id, std::string_view payload,
                                         std::optional<int> ancillaryFd, std::string_view what) {
    if (!conn_->send(payload, ancillaryFd)) {
        throw HandshakeFailedError{std::string{"failed to send "} + std::string{what}};
    }
    std::array<char, kRecvBufSize> buf{};
    while (true) {
        const auto n = conn_->recv(buf);
        if (!n.has_value() || *n == 0) {
            throw HandshakeFailedError{std::string{"connection closed awaiting "} +
                                       std::string{what}};
        }
        auto inbound = codec::decode(std::string_view{buf.data(), *n});
        if (!inbound.has_value()) {
            continue;  // ignore undecodable frames during setup
        }
        if (auto* resp = std::get_if<WireResponse>(&*inbound)) {
            if (resp->id == id) {
                return std::move(*resp);
            }
            continue;  // a response to some other id (shouldn't happen in setup)
        }
        // An event arrived during setup. Parameter events are superseded by the
        // get-all in fetchInitialParams, so they stay dropped. Every other event
        // is one-shot with no re-fetch — most importantly the focus-gain payload
        // (focus.gained + input.snapshot + input.player_connected) that cubed
        // re-delivers the instant a supervised-launched app's name binds
        // (LEDCube/cube#9). Park it for the I/O thread to replay; dropping it
        // here left Joystick::isConnected() stuck false and games ran all-AI.
        if (auto* ev = std::get_if<WireEvent>(&*inbound);
            ev != nullptr && !std::holds_alternative<EvParamChanged>(*ev) &&
            !std::holds_alternative<EvParamsChanged>(*ev)) {
            pendingEvents_.push_back(std::move(*ev));
        }
    }
}

void ControlPlaneClient::handshake(std::string_view appName, std::string_view mode,
                                   std::optional<std::string_view> sessionToken) {
    const std::uint64_t helloId = nextId_++;
    const WireResponse hello =
        request(helloId, codec::encodeHello(helloId, kProtocolVersion), std::nullopt, "hello");
    if (!hello.ok) {
        if (hello.error_code == "EVERSION") {
            throw IncompatibleVersionError{"cubed rejected protocol version: " +
                                           hello.error_message};
        }
        throw HandshakeFailedError{"hello rejected: " + hello.error_code + " " +
                                   hello.error_message};
    }

    const std::uint64_t regId = nextId_++;
    const WireResponse reg = request(
        regId, codec::encodeRegister(regId, appName, mode, sessionToken), std::nullopt,
        "register");
    if (!reg.ok) {
        throw HandshakeFailedError{"register rejected: " + reg.error_code + " " +
                                   reg.error_message};
    }
    journalLog(LogLevel::info, "register",
               std::string{"registered with cubed ("} + std::string{mode} + " mode)");
}

void ControlPlaneClient::registerBuffer(std::uint32_t bufferId, int fd, std::uint32_t width,
                                        std::uint32_t height, std::uint32_t stride,
                                        std::uint32_t size, BufferFormat format) {
    const std::uint64_t id = nextId_++;
    const WireResponse resp =
        request(id, codec::encodeBufferRegister(id, bufferId, width, height, stride, size, format),
                fd, "buffer.register");
    if (!resp.ok) {
        throw HandshakeFailedError{"buffer.register rejected: " + resp.error_code + " " +
                                   resp.error_message};
    }
}

bool ControlPlaneClient::fetchInitialParams(std::string_view appName, ParamStore& store) {
    const std::uint64_t descId = nextId_++;
    const WireResponse desc =
        request(descId, codec::encodeDescribe(descId, appName), std::nullopt, "describe");
    if (!desc.ok) {
        if (!loggedDescribeFallback_) {
            journalLog(LogLevel::warning, "describe",
                       "cubed describe unavailable (" + desc.error_code +
                           "); running with schema defaults until it is implemented");
            loggedDescribeFallback_ = true;
        }
        return false;
    }

    const std::uint64_t getId = nextId_++;
    const WireResponse all =
        request(getId, codec::encodeGetAll(getId, appName), std::nullopt, "get-all");
    if (!all.ok) {
        if (!loggedDescribeFallback_) {
            journalLog(LogLevel::warning, "get-all",
                       "cubed get-all unavailable (" + all.error_code +
                           "); running with schema defaults");
            loggedDescribeFallback_ = true;
        }
        return false;
    }

    // get-all result: {"seq":N,"values":{key:{type,value}, ...}}
    using nlohmann::json;
    const json result = json::parse(all.result_json, nullptr, false);
    if (result.is_discarded() || !result.is_object() || !result.contains("values")) {
        return false;
    }
    for (const auto& [key, vj] : result.at("values").items()) {
        if (!vj.is_object() || !vj.contains("type") || !vj.contains("value")) {
            continue;
        }
        const std::string type = vj.at("type").get<std::string>();
        const json& v = vj.at("value");
        if (type == "bool" && v.is_boolean()) {
            store.seed(key, v.get<bool>());
        } else if (type == "int" && v.is_number_integer()) {
            store.seed(key, static_cast<int>(v.get<std::int64_t>()));
        } else if (type == "float" && v.is_number()) {
            store.seed(key, static_cast<float>(v.get<double>()));
        } else if ((type == "string" || type == "enum") && v.is_string()) {
            store.seed(key, v.get<std::string>());
        }
    }
    return true;
}

bool ControlPlaneClient::sendPresent(std::uint64_t seq, std::uint32_t bufferId,
                                     std::optional<std::uint32_t> layer) noexcept {
    const std::uint64_t id = nextId_++;
    return conn_->send(codec::encodePresent(id, seq, bufferId, layer), std::nullopt);
}

std::optional<std::uint32_t>
ControlPlaneClient::acquireOverlay(OverlayInputMode input, std::optional<std::int32_t> z) {
    const std::uint64_t id = nextId_++;
    const WireResponse resp = request(
        id, codec::encodeOverlayAcquire(id, z, input), std::nullopt, "overlay.acquire");
    if (!resp.ok) {
        if (resp.error_code == "EPERM") {
            throw OverlayNotPermittedError{"overlay.acquire denied: " + resp.error_message};
        }
        journalLog(LogLevel::warning, "overlay.acquire",
                   "overlay.acquire rejected: " + resp.error_code + " " + resp.error_message);
        return std::nullopt;
    }
    using nlohmann::json;
    const json result = json::parse(resp.result_json, nullptr, false);
    if (result.is_discarded() || !result.is_object() || !result.contains("layer") ||
        !result.at("layer").is_number()) {
        return std::nullopt;
    }
    return result.at("layer").get<std::uint32_t>();
}

bool ControlPlaneClient::releaseOverlay(std::uint32_t layer) {
    const std::uint64_t id = nextId_++;
    const WireResponse resp =
        request(id, codec::encodeOverlayRelease(id, layer), std::nullopt, "overlay.release");
    return resp.ok;
}

bool ControlPlaneClient::launchApp(std::string_view app, std::optional<TransitionSpec> transition) {
    const std::uint64_t id = nextId_++;
    const WireResponse resp =
        request(id, codec::encodeLaunch(id, app, transition), std::nullopt, "launch");
    return resp.ok;
}

bool ControlPlaneClient::focusApp(std::string_view app, std::optional<TransitionSpec> transition) {
    const std::uint64_t id = nextId_++;
    const WireResponse resp =
        request(id, codec::encodeFocus(id, app, transition), std::nullopt, "focus");
    return resp.ok;
}

std::optional<EvFrameStreamBound>
ControlPlaneClient::awaitFrameStreamBound(std::chrono::milliseconds timeout) noexcept {
    // SO_RCVTIMEO bounds each recvmsg; the deadline below bounds the total wait
    // across multiple intervening messages (responses, other events).
    conn_->setRecvTimeout(timeout);
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    std::array<char, kRecvBufSize> buf{};
    while (std::chrono::steady_clock::now() < deadline) {
        const auto n = conn_->recv(buf);
        if (!n.has_value() || *n == 0) {
            break;  // recv error / timeout / EOF
        }
        auto inbound = codec::decode(std::string_view{buf.data(), *n});
        if (!inbound.has_value()) {
            continue;
        }
        if (auto* ev = std::get_if<WireEvent>(&*inbound)) {
            if (auto* bound = std::get_if<EvFrameStreamBound>(ev)) {
                conn_->setRecvTimeout(std::chrono::milliseconds{0});  // restore blocking
                return *bound;
            }
        }
        // Drop responses and other events during the bound wait.
    }
    conn_->setRecvTimeout(std::chrono::milliseconds{0});  // restore blocking
    return std::nullopt;
}

bool ControlPlaneClient::sendRaw(std::string_view payload) noexcept {
    return conn_->send(payload, std::nullopt);
}

void ControlPlaneClient::shutdownConnection() noexcept {
    if (conn_ && conn_->fd() >= 0) {
        ::shutdown(conn_->fd(), SHUT_RDWR);
    }
}

std::optional<Inbound> ControlPlaneClient::receive() noexcept {
    std::array<char, kRecvBufSize> buf{};
    const auto n = conn_->recv(buf);
    if (!n.has_value() || *n == 0) {
        return std::nullopt;
    }
    return codec::decode(std::string_view{buf.data(), *n});
}

}  // namespace cube::detail
