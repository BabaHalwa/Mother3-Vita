#include "host_window.h"

#include "audio_output.h"
#include "gpu_ppu.h"
#include "raster_worker.h"
#include "performance.h"
#include "logging.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>

#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <vita2d.h>

namespace gbarecomp {
namespace {

constexpr unsigned kWidth = 960;
constexpr unsigned kHeight = 544;
constexpr unsigned kGameWidth = 240;
constexpr unsigned kGameHeight = 160;
constexpr unsigned kScale = 3;
constexpr unsigned kLeft = (kWidth - kGameWidth * kScale) / 2;
constexpr unsigned kTop = (kHeight - kGameHeight * kScale) / 2;
struct Backend {
    vita2d_texture* texture = nullptr;
    bool graphics_ready = false;
    bool frame_pending = false;
    vita::AudioOutput audio;
    int submit_vcount = -1;
    unsigned frames = 0;
    unsigned skipped = 0;
    unsigned gpu_frames = 0;
    unsigned software_frames = 0;
    unsigned worst_interval_us = 0;
    std::uint64_t last_frame = 0;
    std::uint64_t last_report = 0;
    int volume = 100;
    bool overlay = false;
    bool select_latch = false;

    ~Backend() {
        if (!graphics_ready) return;
        vita2d_wait_rendering_done();
        vita::raster_worker::close();
        vita::gpu_ppu::close();
        if (texture) vita2d_free_texture(texture);
        vita2d_fini();
    }
};

std::uint32_t rgb(const std::uint8_t* p) {
    return 0xff000000u | std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8)
        | (std::uint32_t(p[2]) << 16);
}

void upload(vita2d_texture* texture, const std::uint8_t* source) {
    auto* pixels = static_cast<std::uint32_t*>(vita2d_texture_get_datap(texture));
    const auto pitch = vita2d_texture_get_stride(texture) / sizeof(*pixels);
    for (unsigned y = 0; y < kGameHeight; ++y) {
        auto* row = pixels + y * pitch;
        for (unsigned x = 0; x < kGameWidth; ++x, source += 3) {
            row[x] = rgb(source);
        }
    }
}

void meters(const Backend& host) {
    if (!host.overlay) return;
    // Three bars in the top border: worst frame interval (ms), audio
    // queue duration (ms), and count of audio underruns.
    constexpr std::array colors{0xff40d0ffu, 0xff30d080u, 0xff5040ffu};
    const std::array values{host.worst_interval_us / 1000, host.audio.depth() / 48,
                            host.audio.underruns()};
    for (unsigned i = 0; i < colors.size(); ++i) {
        const auto width = std::min(60u, values[i]) * 4u;
        const float y = 5 + 7 * i;
        vita2d_draw_rectangle(kLeft, y, 240, 4, 0xff181818u);
        if (width) vita2d_draw_rectangle(kLeft, y, width, 4, colors[i]);
    }
}

}  // namespace

HostWindow::HostWindow() = default;
HostWindow::~HostWindow() { close(); }
bool HostWindow::is_available() { return true; }

bool HostWindow::open(int, int width, int height, const char*, const char*, bool, bool, bool, bool) {
    if (open_) return width == kGameWidth && height == kGameHeight;
    if (width != kGameWidth || height != kGameHeight) return false;
    auto host = std::make_unique<Backend>();
    if (!vita::perf.no_video) {
        vita::startup_checkpoint("initializing GXM display");
        if (vita2d_init_advanced(vita::gpu_ppu::kVertexPoolBytes) != 1) {
            std::fprintf(stderr, "vita2d initialization failed\n");
            return false;
        }
        host->graphics_ready = true;
        host->texture = vita2d_create_empty_texture(kGameWidth, kGameHeight);
        if (!host->texture) {
            std::fprintf(stderr, "game texture allocation failed\n");
            return false;
        }
        vita2d_set_clear_color(0xff000000u);
        vita2d_set_vblank_wait(0);
        vita2d_texture_set_filters(host->texture, SCE_GXM_TEXTURE_FILTER_POINT,
                                  SCE_GXM_TEXTURE_FILTER_POINT);
        vita::startup_checkpoint(vita::gpu_ppu::open() ? "GXM tile PPU available" : "software PPU active");
        vita::startup_checkpoint(vita::raster_worker::open() ?
            "software PPU worker available" : "synchronous software PPU active");
        vita::startup_checkpoint("GXM display ready");
    }
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    if (vita::perf.no_audio) {
        vita::startup_checkpoint("host audio bypass active");
    } else {
        vita::startup_checkpoint("opening audio output");
        vita::startup_checkpoint(host->audio.open() ? "audio output ready" : "audio output unavailable");
    }
    host->last_report = sceKernelGetProcessTimeWide();
    if (vita::perf.enabled) vita::perf.last = host->last_report;
    std::printf("display 960x544 raster=240x160 scale=3 backend=vita2d video_bypassed=%d\n",
                vita::perf.no_video);
    impl_ = host.release();
    open_ = true;
    return true;
}

void HostWindow::close() {
    if (!open_) return;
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
            const bool native = vita::gpu_ppu::ready();
            if (host.frame_pending) {
                vita::PhaseTimer sync_timer(vita::Phase::sync);
                vita2d_wait_rendering_done();
            }
            {
                vita::PhaseTimer scale_timer(vita::Phase::scale);
                if (native) vita::gpu_ppu::upload();
                else upload(host.texture, frame);
            }
            vita2d_start_drawing();
            vita2d_clear_screen();
            if (native) {
                vita::gpu_ppu::draw();
                ++host.gpu_frames;
            } else {
                vita2d_draw_texture_scale(host.texture, kLeft, kTop, kScale, kScale);
                ++host.software_frames;
            }
            meters(host);
            vita2d_end_drawing();
            vita2d_swap_buffers();
            host.frame_pending = true;
            host.submit_vcount = sceDisplayGetVcount();
        }
    }

    if (now - host.last_report >= 2000000) {
        SceKernelFreeMemorySizeInfo memory{};
        memory.size = sizeof(memory);
        const auto status = sceKernelGetFreeMemorySize(&memory);
        const auto fps = host.frames * 1000000.0 / (now - host.last_report);
        std::fprintf(stderr, "host_fps=%.3f worst_interval_us=%u display_skips=%u "
                    "audio_queue=%u audio_underruns=%u audio_dropped=%u "
                    "mem_status=%d free_user=%d free_cdram=%d gpu_ppu_frames=%u software_ppu_frames=%u\n",
                    fps, host.worst_interval_us, host.skipped, host.audio.depth(),
                    host.audio.underruns(), host.audio.dropped(), status,
                    memory.size_user, memory.size_cdram, host.gpu_frames, host.software_frames);
        vita::log_performance(host.frames, now - host.last_report);
        vita::gpu_ppu::log_stats();
        vita::raster_worker::log_stats();
        host.frames = host.skipped = host.worst_interval_us = 0;
        host.gpu_frames = host.software_frames = 0;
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
