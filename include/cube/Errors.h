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

}  // namespace cube
