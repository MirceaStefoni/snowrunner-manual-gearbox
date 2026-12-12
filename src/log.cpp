#include "log.hpp"
#include <windows.h>
#include <cstdio>
#include <share.h>
#include <mutex>

namespace mg {

namespace {
std::mutex mutex;
FILE* stream{};
}

void log_open(const std::filesystem::path& file) {
    std::lock_guard lock(mutex);
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (stream) std::fclose(stream);
    stream = _wfsopen(file.c_str(), L"w", _SH_DENYWR);
}

void log(const std::string& text) {
    std::lock_guard lock(mutex);
    if (!stream) return;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    std::fprintf(stream, "%02d:%02d:%02d.%03d %s\n", now.wHour, now.wMinute, now.wSecond, now.wMilliseconds, text.c_str());
    std::fflush(stream);
}

}
