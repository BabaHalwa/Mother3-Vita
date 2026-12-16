#include "host_platform.h"
#include "host_window.h"
#include "logging.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <psp2/io/fcntl.h>

namespace {

constexpr unsigned kWidth = 240;
constexpr unsigned kHeight = 160;
constexpr unsigned kRate = 32768;

bool test_file() {
    constexpr char path[] = "ux0:data/mother3/diagnostic-save.tmp";
    constexpr std::uint32_t marker = 0x12345678;
    int fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return false;
    const auto written = sceIoWrite(fd, &marker, sizeof(marker));
    const auto close_result = sceIoClose(fd);
    fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return false;
    std::uint32_t value{};
    const auto read = sceIoRead(fd, &value, sizeof(value));
    sceIoClose(fd);
    sceIoRemove(path);
    return written == sizeof(marker) && close_result == 0 &&
           read == sizeof(value) && value == marker;
}

}  // namespace

int main() {
    vita::start_log("ux0:data/mother3/diagnostic.log");
    std::printf("Mother3 Vita diagnostic save_io=%s\n", test_file() ? "ok" : "failed");
    gbarecomp::HostWindow window;
    if (!window.open()) return 1;
    window.set_fps_readout(true);
    gbarecomp::FramePacer pacer;
    static std::array<std::uint8_t, kWidth * kHeight * 3> frame{};
    std::array<std::int16_t, 560> pcm{};
    unsigned phase = 0;
    unsigned audio_cycles = 0;
    int cursor_x = 120;
    int cursor_y = 70;
    while (true) {
        const auto input = window.pump();
        if (input.quit) break;
        const auto down = [&](unsigned bit) { return (input.keyinput & (1u << bit)) == 0; };
        cursor_x = std::clamp(cursor_x + down(4) - down(5), 0, int(kWidth) - 1);
        cursor_y = std::clamp(cursor_y + down(7) - down(6), 0, int(kHeight) - 13);
        for (unsigned y = 0; y < kHeight; ++y) {
            for (unsigned x = 0; x < kWidth; ++x) {
                const auto i = (y * kWidth + x) * 3;
                const auto grid = ((x ^ y) & 1u) ? 48 : 32;
                const bool cursor = int(x) == cursor_x || int(y) == cursor_y;
                frame[i] = cursor ? 255 : grid;
                frame[i + 1] = y >= kHeight - 12 && down(x / 24) ? 255 : grid;
                frame[i + 2] = cursor ? 255 : grid;
            }
        }
        // 32768 Hz is one sample per 512 GBA clocks.
        audio_cycles += 280896;
        const auto count = audio_cycles / 512;
        audio_cycles %= 512;
        for (unsigned i = 0; i < count; ++i) {
            pcm[i] = down(0) ? (phase < kRate / 2 ? 1200 : -1200) : 0;
            phase = (phase + 440) % kRate;
        }
        window.push_audio_block(pcm.data(), count, kRate);
        window.present(frame.data());
        pacer.wait_for_next_frame();
    }
}
