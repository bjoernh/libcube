#pragma once

#include <string_view>

namespace cube::detail {

/// Severity for structured logging. `debug` is for opt-in diagnostic tracing
/// (e.g. the CUBE_INPUT_DEBUG input path) — silent unless the caller decides to
/// emit it; on Linux it lands at LOG_DEBUG, which journalctl shows by default.
enum class LogLevel { debug, info, warning, error };

/// Log a transport-level message. On Linux this goes to sd-journal with a
/// `CUBE_*` structured field; if libsystemd is unavailable at build time it
/// falls back to stderr. App stderr is never touched by libcube.
void journalLog(LogLevel level, std::string_view event, std::string_view message);

}  // namespace cube::detail
