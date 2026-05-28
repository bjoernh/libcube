#pragma once

#include <string_view>

namespace cube::detail {

/// Severity for structured logging.
enum class LogLevel { info, warning, error };

/// Log a transport-level message. On Linux this goes to sd-journal with a
/// `CUBE_*` structured field; if libsystemd is unavailable at build time it
/// falls back to stderr. App stderr is never touched by libcube.
void journalLog(LogLevel level, std::string_view event, std::string_view message);

}  // namespace cube::detail
