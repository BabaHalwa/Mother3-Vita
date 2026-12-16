#include "host_window.h"

#include "audio_output.h"
#include "performance.h"
#include "logging.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <memory>

#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>

namespace gbarecomp {
namespace {

constexpr unsigned kWidth = 960;
constexpr unsigned kHeight = 544;
constexpr unsigned kPitch = 1024;
constexpr unsigned kGameWidth = 240;
constexpr unsigned kGameHeight = 160;
constexpr unsigned kScale = 3;
constexpr unsigned kLeft = (kWidth - kGameWidth * kScale) / 2;
constexpr unsigned kTop = (kHeight - kGameHeight * kScale) / 2;
constexpr unsigned kAlignment = 256 * 1024;
constexpr unsigned kBufferBytes =
    (kPitch * kHeight * sizeof(std::uint32_t) + kAlignment - 1) & ~(kAlignment - 1);

struct Surface {
    int uid = -1;
    std::uint32_t* pixels = nullptr;

    ~Surface() {
        if (uid >= 0) sceKernelFreeMemBlock(uid);
    }

    bool allocate() {
        uid = sceKernelAllocMemBlock("gba-display", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                                     kBufferBytes, nullptr);
        void* base = nullptr;
        if (uid < 0 || sceKernelGetMemBlockBase(uid, &base) < 0 || !base) return false;
        pixels = static_cast<std::uint32_t*>(base);
        std::fill_n(pixels, kPitch * kHeight, 0xff000000u);
        return true;
    }
};

struct Backend {
    Surface surfaces[2];
    vita::AudioOutput audio;
    unsigned next = 0;
    int submit_vcount = -1;
    unsigned frames = 0;
    unsigned skipped = 0;
    unsigned worst_interval_us = 0;
    std::uint64_t last_frame = 0;
    std::uint64_t last_report = 0;
    int volume = 100;
    bool overlay = false;
    bool select_latch = false;
};

std::uint32_t rgb(const std::uint8_t* p) {
    return 0xff000000u | std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8)
        | (std::uint32_t(p[2]) << 16);
}

void blit(std::uint32_t* target, const std::uint8_t* source) {
    std::array<std::uint32_t, kGameWidth * kScale> scanline;
    for (unsigned y = 0; y < kGameHeight; ++y) {
        for (unsigned x = 0; x < kGameWidth; ++x, source += 3) {
            const auto pixel = rgb(source);
            scanline[3 * x] = scanline[3 * x + 1] = scanline[3 * x + 2] = pixel;
        }
        auto* row = target + (kTop + kScale * y) * kPitch + kLeft;
        for (unsigned repeat = 0; repeat < kScale; ++repeat, row += kPitch) {
            std::memcpy(row, scanline.data(), sizeof(scanline));
        }
    }
}

void meters(const Backend& host, std::uint32_t* pixels) {
    // Three bars in the top border: worst frame interval (ms), audio
    // queue duration (ms), and count of audio underruns.
    constexpr std::array colors{0xff40d0ffu, 0xff30d080u, 0xff5040ffu};
    const std::array values{host.worst_interval_us / 1000, host.audio.depth() / 48,
                            host.audio.underruns()};
    for (unsigned i = 0; i < colors.size(); ++i) {
        const auto width = host.overlay ? std::min(60u, values[i]) * 4u : 0u;
        const auto background = host.overlay ? 0xff181818u : 0xff000000u;
        for (unsigned y = 0; y < 4; ++y) {
            auto* row = pixels + (5 + 7 * i + y) * kPitch + kLeft;
            std::fill_n(row, width, colors[i]);
            std::fill_n(row + width, 240 - width, background);
        }
    }
}

}  // namespace

HostWindow::HostWindow() = default;
HostWindow::~HostWindow() { close(); }
bool HostWindow::is_available() { return true; }

bool HostWindow::open(int, int width, int height, const char*, const char*, bool, bool, bool, bool) {
    if (open_) return width == kGameWidth && height == kGameHeight;
    if (width != kGameWidth || height != kGameHeight) return false;
    vita::startup_checkpoint("allocating display framebuffers");
    auto host = std::make_unique<Backend>();
    for (auto& surface : host->surfaces) {
        if (!surface.allocate()) {
            std::fprintf(stderr, "display framebuffer allocation failed\n");
            return false;
        }
    }
    vita::startup_checkpoint("display framebuffers ready");
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    if (vita::perf.no_audio) {
        vita::startup_checkpoint("host audio bypass active");
    } else {
        vita::startup_checkpoint("opening audio output");
        vita::startup_checkpoint(host->audio.open() ? "audio output ready" : "audio output unavailable");
    }
    host->last_report = sceKernelGetProcessTimeWide();
    if (vita::perf.enabled) vita::perf.last = host->last_report;
    std::printf("display 960x544 pitch=%u raster=240x160 scale=3 cdram_bytes=%u\n",
                kPitch, 2 * kBufferBytes);
    impl_ = host.release();
    open_ = true;
    return true;
}

void HostWindow::close() {
    if (!open_) return;
    sceDisplaySetFrameBuf(nullptr, SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    delete static_cast<Backend*>(impl_);
    impl_ = nullptr;
    open_ = false;
}

void HostWindow::present(const std::uint8_t* frame) { present(frame, kGameWidth, kGameHeight); }
void HostWindow::present(const std::uint8_t* frame, unsigned width, unsigned height) {
    if (!open_ || !frame || width != kGameWidth || height != kGameHeight) return;
    auto& host = *static_cast<Backend*>(impl_);
    const auto now = sceKernelGetProcessTimeWide();
    if (host.last_frame) {
        const auto interval = std::min<std::uint64_t>(now - host.last_frame, UINT32_MAX);
        host.worst_interval_us = std::max(host.worst_interval_us, static_cast<unsigned>(interval));
    }
    host.last_frame = now;
    ++host.frames;

    if (!vita::perf.no_video) {
        vita::PhaseTimer present_timer(vita::Phase::present);
        if (sceDisplayGetVcount() == host.submit_vcount) {
            ++host.skipped;
        } else {
            auto* target = host.surfaces[host.next].pixels;
            {
                vita::PhaseTimer scale_timer(vita::Phase::scale);
                blit(target, frame);
                meters(host, target);
            }
            SceDisplayFrameBuf buffer{sizeof(buffer), target, kPitch,
                                     SCE_DISPLAY_PIXELFORMAT_A8B8G8R8, kWidth, kHeight};
            const auto result = sceDisplaySetFrameBuf(&buffer, SCE_DISPLAY_SETBUF_NEXTFRAME);
            if (result >= 0) {
                host.submit_vcount = sceDisplayGetVcount();
                host.next ^= 1u;
            } else if (host.skipped++ == 0) {
                std::fprintf(stderr, "display_submit error=%#x\n", static_cast<unsigned>(result));
            }
        }
    }

    if (now - host.last_report >= 2000000) {
        SceKernelFreeMemorySizeInfo memory{};
        memory.size = sizeof(memory);
        const auto status = sceKernelGetFreeMemorySize(&memory);
        const auto fps = host.frames * 1000000.0 / (now - host.last_report);
        std::printf("host_fps=%.3f worst_interval_us=%u display_skips=%u "
                    "audio_queue=%u audio_underruns=%u audio_dropped=%u "
                    "mem_status=%d free_user=%d free_cdram=%d\n",
                    fps, host.worst_interval_us, host.skipped, host.audio.depth(),
                    host.audio.underruns(), host.audio.dropped(), status,
                    memory.size_user, memory.size_cdram);
        vita::log_performance(host.frames, now - host.last_report);
        host.frames = host.skipped = host.worst_interval_us = 0;
        host.last_report = now;
    }
}
void HostWindow::present_scaled(const std::uint8_t* frame, int factor) {
    if (factor == 1) present(frame);
}
bool HostWindow::display_timing(std::chrono::nanoseconds*, std::chrono::steady_clock::time_point*) const {
    return false;  // The guest pacer must not lock to the display refresh rate.
}

HostWindow::Events HostWindow::pump() {
    Events events;
    if (!open_) return events;
    SceCtrlData pad{};
    if (sceCtrlPeekBufferPositive(0, &pad, 1) <= 0) return events;
    const auto down = [&](unsigned bit) { return (pad.buttons & bit) != 0; };
    const std::array pressed{
        down(SCE_CTRL_CROSS), down(SCE_CTRL_CIRCLE), down(SCE_CTRL_SELECT),
        down(SCE_CTRL_START), down(SCE_CTRL_RIGHT) || pad.lx > 192,
        down(SCE_CTRL_LEFT) || pad.lx < 64, down(SCE_CTRL_UP) || pad.ly < 64,
        down(SCE_CTRL_DOWN) || pad.ly > 192, down(SCE_CTRL_RTRIGGER), down(SCE_CTRL_LTRIGGER)};
    for (unsigned bit = 0; bit < pressed.size(); ++bit) {
        if (pressed[bit]) events.keyinput &= static_cast<std::uint16_t>(~(1u << bit));
    }

    auto& host = *static_cast<Backend*>(impl_);
    const bool toggle = down(SCE_CTRL_SELECT) && down(SCE_CTRL_TRIANGLE);
    if (toggle && !host.select_latch) host.overlay = !host.overlay;
    host.select_latch = toggle;
    events.quit = down(SCE_CTRL_SELECT) && down(SCE_CTRL_START) && down(SCE_CTRL_TRIANGLE);
    if (toggle) events.keyinput |= 1u << 2;
    return events;
}
void HostWindow::push_audio_samples(const std::int16_t* samples, std::size_t count) {
    push_audio_block(samples, count, 65536);
}
void HostWindow::push_audio_block(const std::int16_t* samples, std::size_t count, std::uint32_t rate) {
    if (!open_ || vita::perf.no_audio) return;
    auto& host = *static_cast<Backend*>(impl_);
    host.audio.push(samples, count, rate, host.volume);
}
void HostWindow::set_volume(int pct) {
    if (open_) static_cast<Backend*>(impl_)->volume = std::clamp(pct, 0, 100);
}
int HostWindow::volume() const { return open_ ? static_cast<Backend*>(impl_)->volume : 100; }
void HostWindow::set_audio_enabled(bool value) {
    if (open_) static_cast<Backend*>(impl_)->audio.set_enabled(value);
}
bool HostWindow::audio_enabled() const {
    return open_ && static_cast<Backend*>(impl_)->audio.enabled();
}
bool HostWindow::drawable_size(int* width, int* height) const {
    if (!open_) return false;
    if (width) *width = kWidth;
    if (height) *height = kHeight;
    return true;
}
bool HostWindow::set_surface_size(int width, int height) {
    return open_ && width == kGameWidth && height == kGameHeight;
}

void HostWindow::set_title(const char*) {}
void HostWindow::load_input_config(const char*, bool, int) {}
void HostWindow::set_fullscreen(int) {}
int HostWindow::fullscreen() const { return 0; }
void HostWindow::adjust_scale(int) {}
int HostWindow::window_scale() const { return kScale; }
void HostWindow::set_linear_filter(bool) {}
bool HostWindow::linear_filter() const { return false; }
bool HostWindow::saved_audio_enhanced(bool&) const { return false; }
void HostWindow::save_audio_enhanced(bool) {}
void HostWindow::set_integer_scale(bool, bool) {}
bool HostWindow::integer_scale() const { return true; }
void HostWindow::set_resize_driven_view(bool) {}
void HostWindow::set_menu_scancode(int) {}
void HostWindow::set_fill_display(bool) {}
bool HostWindow::fill_display() const { return false; }
void HostWindow::configure_touch(bool, std::uint32_t, int, bool) {}
void HostWindow::set_touch_config_dir(const char*) {}
bool HostWindow::touch_pad_visible() const { return false; }
void HostWindow::set_touch_pad_visible(bool) {}
void HostWindow::set_view_margins(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) {}
void HostWindow::set_host_overlay(void (*)(HostOverlay*)) {}
float HostWindow::px_per_mm() const { return 0.0f; }
void HostWindow::set_presentation_anchor_top(bool) {}
bool HostWindow::wait_for_foreground() { return true; }
void HostWindow::haptic_pulse(int, float) {}
void host_haptic_pulse(int, float) {}
void host_request_settings_menu() {}
void HostWindow::set_fps_readout(bool on) {
    if (open_) static_cast<Backend*>(impl_)->overlay = on;
}
bool HostWindow::fps_readout() const { return open_ && static_cast<Backend*>(impl_)->overlay; }
bool HostWindow::assist_tools_enabled() const { return false; }
int HostWindow::fast_forward_multiplier() const { return 1; }
void HostWindow::service_events() {}

}  // namespace gbarecomp
