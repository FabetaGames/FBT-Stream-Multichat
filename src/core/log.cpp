#include "core/log.hpp"

#include <cstdio>

namespace uc {

namespace {
void stderr_sink(LogLevel level, const char *message)
{
	static const char *names[] = {"error", "warning", "info", "debug"};
	fprintf(stderr, "[unified-chat][%s] %s\n", names[(int)level], message);
}
LogSink g_sink = stderr_sink;
} // namespace

void set_log_sink(LogSink sink)
{
	g_sink = sink ? sink : stderr_sink;
}

void log(LogLevel level, const char *fmt, ...)
{
	char buf[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	g_sink(level, buf);
}

} // namespace uc
