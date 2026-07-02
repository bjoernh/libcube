#pragma once

#include <stdexcept>
#include <string>

namespace cube {

/// Setup-phase: misconfigured environment ($CUBE_HOST malformed, unknown
/// $CUBE_BACKEND, etc.).
class ConfigError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Setup-phase: schema.toml could not be parsed.
class SchemaParseError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Setup-phase: cubed rejected hello / register.
class HandshakeFailedError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Setup-phase: protocol version mismatch reported by cubed.
class IncompatibleVersionError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Programming error: read of a parameter not declared in schema.
class UnknownParamError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Steady-state: control connection lost mid-flight.
class ConnectionLostError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Steady-state: frame transport unrecoverable error.
class FrameTransportLostError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Overlay capability denied: an `overlay.acquire` from a client without overlay
/// capability (cubed replies `EPERM`, SDS v7 §5.13/§6.1). Surfaced distinctly so
/// callers can tell capability denial from a transport/other failure.
class OverlayNotPermittedError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Overlay resource exhausted: cubed replied `EBUSY` to `overlay.acquire` or
/// `buffer.register` — the per-connection (4) / global (16) overlay cap, or the
/// buffer-slot cap, is reached (SDS v7 §5.13, D2). A mid-run condition, distinct
/// from a handshake/transport failure so a caller can back off and retry.
class OverlayBusyError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Malformed request rejected by cubed (`EBADREQ` / `ETYPE`) — the SDK encoded a
/// request cubed could not parse or type-check. A programming/protocol error,
/// surfaced distinctly from capability (`EPERM`) and resource (`EBUSY`) denial so
/// it is never mistaken for a handshake failure.
class OverlayRequestError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// A steady-state control request (overlay.acquire/release, launch, focus) went
/// unanswered past its deadline — a hung or wedged daemon. Bounded so the render
/// loop can never block past systemd's stop window (SDS v7 §5.2).
class ControlRequestTimeoutError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

}  // namespace cube
