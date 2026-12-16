#pragma once

#include <cstdio>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>

namespace vita {

inline void startup_checkpoint(const char* stage) {
    std::fputs("[startup] ", stderr);
    std::fputs(stage, stderr);
    std::fputc('\n', stderr);
    std::fflush(stderr);
}

inline void start_log(const char* path) {
    sceIoMkdir("ux0:data/mother3", 0777);
    if (auto* log = std::fopen(path, "w")) std::fclose(log);
    if (std::freopen(path, "a", stdout)) std::setvbuf(stdout, nullptr, _IOLBF, 0);
    if (std::freopen(path, "a", stderr)) std::setvbuf(stderr, nullptr, _IOLBF, 0);
}

}  // namespace vita
