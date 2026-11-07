#include "platform/log.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace bs::log {
namespace {

uint32_t g_channels = 0;

void vprint(const char *prefix, const char *fmt, va_list ap) {
    std::fputs(prefix, stderr);
    std::vfprintf(stderr, fmt, ap);
    std::fputc('\n', stderr);
}

}  // namespace

void init_from_env() {
    const char *env = std::getenv("BS_TRACE");
    if (env == nullptr) return;
    std::string_view rest(env);
    while (!rest.empty()) {
        const size_t comma = rest.find(',');
        const std::string_view name = rest.substr(0, comma);
        if (name == "int") g_channels |= uint32_t(Channel::Int);
        else if (name == "dos") g_channels |= uint32_t(Channel::Dos);
        else if (name == "dpmi") g_channels |= uint32_t(Channel::Dpmi);
        else if (name == "port") g_channels |= uint32_t(Channel::Port);
        else if (name == "mem") g_channels |= uint32_t(Channel::Mem);
        else if (name == "all") g_channels = ~0u;
        if (comma == std::string_view::npos) break;
        rest.remove_prefix(comma + 1);
    }
}

bool enabled(Channel c) { return (g_channels & uint32_t(c)) != 0; }

void trace(Channel c, const char *fmt, ...) {
    if (!enabled(c)) return;
    va_list ap;
    va_start(ap, fmt);
    vprint("[trace] ", fmt, ap);
    va_end(ap);
}

void info(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprint("[info] ", fmt, ap);
    va_end(ap);
}

void warn(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprint("[warn] ", fmt, ap);
    va_end(ap);
}

void fatal(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprint("[fatal] ", fmt, ap);
    va_end(ap);
    std::fflush(stderr);
    std::abort();
}

}  // namespace bs::log
