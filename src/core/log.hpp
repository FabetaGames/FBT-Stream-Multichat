#pragma once

#include <cstdarg>

namespace uc {

enum class LogLevel { Error, Warning, Info, Debug };

using LogSink = void (*)(LogLevel level, const char *message);

/* Defaults to stderr; the plugin redirects it to the OBS log. */
void set_log_sink(LogSink sink);
void log(LogLevel level, const char *fmt, ...);

} // namespace uc
