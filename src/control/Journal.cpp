#include "Journal.h"

#include <string>

#if defined(LIBCUBE_HAVE_SYSTEMD)
#include <systemd/sd-journal.h>
#else
#include <iostream>
#endif

namespace cube::detail {

namespace {

#if defined(LIBCUBE_HAVE_SYSTEMD)
[[nodiscard]] int toPriority(LogLevel level) noexcept {
    switch (level) {
    case LogLevel::debug:
        return LOG_DEBUG;
    case LogLevel::info:
        return LOG_INFO;
    case LogLevel::warning:
        return LOG_WARNING;
    case LogLevel::error:
        return LOG_ERR;
    }
    return LOG_INFO;
}
#else
[[nodiscard]] const char* levelName(LogLevel level) noexcept {
    switch (level) {
    case LogLevel::debug:
        return "DEBUG";
    case LogLevel::info:
        return "INFO";
    case LogLevel::warning:
        return "WARNING";
    case LogLevel::error:
        return "ERROR";
    }
    return "INFO";
}
#endif

}  // namespace

void journalLog(LogLevel level, std::string_view event, std::string_view message) {
#if defined(LIBCUBE_HAVE_SYSTEMD)
    const std::string eventField = "CUBE_EVENT=" + std::string{event};
    const std::string msgField = "MESSAGE=" + std::string{message};
    sd_journal_send("%s", msgField.c_str(), "%s", eventField.c_str(), "SYSLOG_IDENTIFIER=libcube",
                    "PRIORITY=%d", toPriority(level), nullptr);
#else
    std::clog << "libcube[" << levelName(level) << "] " << event << ": " << message << '\n';
#endif
}

}  // namespace cube::detail
