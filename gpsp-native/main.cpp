// SPDX-License-Identifier: GPL-2.0-only
#include "audio_output.h"
#include "logging.h"
#ifdef GPSP_WIDESCREEN
#include "widescreen.h"
#endif

#include <libretro.h>
#include <vita2d.h>
#include <zlib.h>
#include <psp2/appmgr.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

extern "C" {
unsigned _newlib_heap_size_user = 96 * 1024 * 1024;
extern int dynarec_enable;
extern int _newlib_vm_size_user;
unsigned __real_execute_arm_translate(unsigned cycles);
int __real_sceKernelOpenVMDomain();
#ifdef GPSP_WIDESCREEN
extern std::uint8_t ewram[], vram[];
extern std::uint16_t palette_ram_converted[], io_registers[], oam_ram[];
#endif
}

namespace {
constexpr char log_path[] = "ux0:data/mother3/gpsp-native.log";
constexpr char directory[] = "ux0:data/mother3";
constexpr char rom[] = "ux0:data/mother3/mother3.gba";
constexpr char bios[] = "ux0:data/mother3/gba_bios.bin";
constexpr char save[] = "ux0:data/mother3/mother3-gpsp.sav";
constexpr char previous_save[] = "ux0:data/mother3/mother3-gpsp.sav.bak";
constexpr char pending_save[] = "ux0:data/mother3/mother3-gpsp.sav.tmp";
constexpr unsigned width = 240, height = 160;
constexpr std::size_t save_size = 64 * 1024;
constexpr std::uint64_t clock_hz = 16777216, frame_ticks = 280896;
std::uint64_t translated_frames;
SceUID vm_block = -1;
bool vm_open;
unsigned audio_rate;
std::uint16_t buttons;
bool fit_display = true;
bool quit, paused, pause_changed, graphics_ready, rendered;
vita2d_texture* texture;
#ifdef GPSP_WIDESCREEN
vita2d_texture* wide_texture;
m3wide::Presentation widescreen;
m3wide::Mode display_mode = m3wide::Mode::enhanced;
m3wide::CinematicBorders cinematic;
unsigned long long extended_frames, extra_ppu_us, widescreen_us;
unsigned measured_frames, wide_frame_clock;
#endif
gpsp_audio::AudioOutput audio;
std::uint64_t last_audio_production, worst_production_gap, late_frames, pacing_rebases;
bool audio_this_frame;
std::uint8_t* battery;
std::array<std::uint8_t, save_size> saved;

bool validate(const char* path, std::size_t expected_bytes, unsigned expected_crc) {
    auto* file = std::fopen(path, "rb");
    if (!file) {
        std::fprintf(stderr, "Missing %s\n", path);
        return false;
    }
    std::array<unsigned char, 16 * 1024> chunk;
    uLong checksum = crc32(0, Z_NULL, 0);
    std::size_t length = 0;
    while (const auto n = std::fread(chunk.data(), 1, chunk.size(), file)) {
        length += n;
        checksum = crc32(checksum, chunk.data(), static_cast<unsigned>(n));
        if (length > expected_bytes) break;
    }
    const bool ok = !std::ferror(file) && length == expected_bytes && checksum == expected_crc;
    std::fclose(file);
    std::fprintf(stderr, "input=%s bytes=%u crc32=%08lx valid=%u\n", path,
                 static_cast<unsigned>(length), checksum, unsigned(ok));
    return ok;
}

bool load_save(const char* path) {
    auto* file = std::fopen(path, "rb");
    if (!file) return false;
    const bool seek_ok = std::fseek(file, 0, SEEK_END) == 0;
    const long size = seek_ok ? std::ftell(file) : -1;
    std::rewind(file);
    const bool ok = (size == long(save_size) || size == long(2 * save_size)) &&
                    std::fread(saved.data(), 1, save_size, file) == save_size;
    std::fclose(file);
    if (ok) {
        std::memcpy(battery, saved.data(), save_size);
        std::fprintf(stderr, "battery_loaded=%s\n", path);
    } else {
        std::fprintf(stderr, "Invalid battery save %s (%ld bytes)\n", path, size);
    }
    return ok;
}

void flush_save(const std::uint8_t* snapshot) {
    if (std::memcmp(saved.data(), snapshot, save_size) == 0) return;
    const auto file = sceIoOpen(pending_save, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    bool ok = false;
    if (file >= 0) {
        ok = sceIoWrite(file, snapshot, save_size) == save_size && sceIoSyncByFd(file, 0) >= 0;
        ok = (sceIoClose(file) == 0) && ok;
    }
    if (ok) {
        SceIoStat info{};
        if (sceIoGetstat(save, &info) >= 0) {
            std::remove(previous_save);
            ok = std::rename(save, previous_save) == 0;
        }
        if (ok) ok = std::rename(pending_save, save) == 0;
    }
    if (ok) std::memcpy(saved.data(), snapshot, save_size);
    else vita::startup_checkpoint("battery save write failed");
}

// The main thread owns the mailbox until it publishes a job. The worker
// releases it only after writing the immutable save snapshot and log batch.
struct Storage {
    std::array<std::uint8_t, save_size> snapshot;
    std::array<char, 4096> log{};
    std::atomic<bool> busy{false}, stopping{false};
    bool save_pending = false;
    std::atomic<unsigned> save_us{0}, log_us{0};
    SceUID thread = -1, signal = -1;

    static int run(unsigned, void* arg) {
        auto& self = **static_cast<Storage**>(arg);
        for (;;) {
            if (!self.busy.load(std::memory_order_acquire)) {
                if (self.stopping.load(std::memory_order_acquire)) break;
                if (self.signal >= 0) {
                    SceUInt timeout = 250000;
                    if (sceKernelWaitSema(self.signal, 1, &timeout) < 0) sceKernelDelayThread(1000);
                } else sceKernelDelayThread(25000);
                continue;
            }
            if (self.save_pending) {
                const auto start = sceKernelGetProcessTimeWide();
                flush_save(self.snapshot.data());
                self.save_us.store(sceKernelGetProcessTimeWide() - start, std::memory_order_relaxed);
            }
            if (self.log[0]) {
                const auto start = sceKernelGetProcessTimeWide();
                if (auto* file = std::fopen(log_path, "a")) {
                    std::fputs(self.log.data(), file);
                    std::fclose(file);
                }
                self.log_us.store(sceKernelGetProcessTimeWide() - start, std::memory_order_relaxed);
            }
            self.busy.store(false, std::memory_order_release);
            if (self.stopping.load(std::memory_order_acquire)) break;
        }
        return 0;
    }

    void start() {
        signal = sceKernelCreateSema("gpsp-storage", 0, 0, 1, nullptr);
        // Use the same documented priority/affinity pair as the working audio worker.
        thread = sceKernelCreateThread("gpsp-storage", run, 0x10000100, 0x10000, 0, 0, nullptr);
        auto* self = this;
        const int started = thread < 0 ? thread : sceKernelStartThread(thread, sizeof self, &self);
        std::fprintf(stderr, "storage semaphore=%08x thread=%08x start=%08x\n",
                     unsigned(signal), unsigned(thread), unsigned(started));
        if (started >= 0) return;
        if (thread >= 0) sceKernelDeleteThread(thread);
        if (signal >= 0) sceKernelDeleteSema(signal);
        thread = signal = -1;
    }

    void submit() {
        busy.store(true, std::memory_order_release);
        if (signal >= 0) sceKernelSignalSema(signal, 1);
    }

    void drain() {
        while (busy.load(std::memory_order_acquire)) sceKernelDelayThread(1000);
    }

    void stop() {
        if (thread < 0) return;
        drain();
        stopping.store(true, std::memory_order_release);
        if (signal >= 0) sceKernelSignalSema(signal, 1);
        sceKernelWaitThreadEnd(thread, nullptr, nullptr);
        sceKernelDeleteThread(thread);
        if (signal >= 0) sceKernelDeleteSema(signal);
    }
} storage;

struct FrameCost {
    unsigned cpu, wait, upload, draw, present, audio, cache, cache_calls, wake_late, total;
};
FrameCost cost{}, longest{};
unsigned previous_wake_late, longest_service_us;

void core_log(retro_log_level, const char* format, ...) {
    std::va_list args;
    va_start(args, format);
    std::vfprintf(stderr, format, args);
    va_end(args);
}

bool environment(unsigned command, void* data) {
    switch (command) {
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        static_cast<retro_log_callback*>(data)->log = core_log;
        return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        *static_cast<const char**>(data) = directory;
        return true;
    case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
        return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        return *static_cast<retro_pixel_format*>(data) == RETRO_PIXEL_FORMAT_RGB565;
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        *static_cast<bool*>(data) = false;
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        auto& variable = *static_cast<retro_variable*>(data);
        if (!std::strcmp(variable.key, "gpsp_bios")) variable.value = "official";
        else if (!std::strcmp(variable.key, "gpsp_drc")) variable.value = "enabled";
        else if (!std::strcmp(variable.key, "gpsp_frameskip")) variable.value = "disabled";
        else if (!std::strcmp(variable.key, "gpsp_boot_mode")) variable.value = "game";
        else return false;
        return true;
    }
    case RETRO_ENVIRONMENT_SET_MESSAGE:
        std::fprintf(stderr, "gpSP: %s\n", static_cast<const retro_message*>(data)->msg);
        return true;
    default:
        return false;
    }
}

void video(const void* pixels, unsigned w, unsigned h, std::size_t pitch) {
    if (!pixels || w != width || h != height || pitch < width * 2) return;
    auto* target = texture;
#ifdef GPSP_WIDESCREEN
    const bool use_canvas = wide_texture != nullptr;
    const auto signal = m3wide::cinematic_signal();
    if (use_canvas) cinematic.update(signal, sceKernelGetProcessTimeWide(), display_mode == m3wide::Mode::enhanced);
    static bool have_field_edges;
    const bool showing_edges = use_canvas && cinematic.width() < float(m3wide::margin);
    // The menu can replace the GBA tilemaps before the closing animation ends.
    // Keep the preceding gameplay strips in the same texture until masked.
    const bool keep_pause_edges = showing_edges && signal.pause && !signal.ready && have_field_edges;
    have_field_edges = showing_edges && (keep_pause_edges || (signal.ready && !signal.battle));
    const m3wide::Memory memory{ewram, vram, palette_ram_converted, io_registers, oam_ram};
    if (use_canvas) {
        w = m3wide::wide_width;
        target = wide_texture;
        if (m3wide::gpsp_wide_measure && m3wide::gpsp_wide_scanlines == height) {
            extra_ppu_us += m3wide::gpsp_wide_render_us;
            ++measured_frames;
        }
        if (showing_edges) ++extended_frames;
    }
#endif
    const auto wait_start = sceKernelGetProcessTimeWide();
    if (rendered) vita2d_wait_rendering_done();
    const auto upload_start = sceKernelGetProcessTimeWide();
    cost.wait += upload_start - wait_start;
    auto* destination = static_cast<std::uint8_t*>(vita2d_texture_get_datap(target));
    const auto stride = vita2d_texture_get_stride(target);
    const auto* source = static_cast<const std::uint8_t*>(pixels);
#ifdef GPSP_WIDESCREEN
    if (use_canvas) {
        const auto start = sceKernelGetProcessTimeWide();
        widescreen.forced_into(reinterpret_cast<std::uint16_t*>(destination), stride / 2, pixels, pitch,
                               memory, keep_pause_edges);
        widescreen_us += sceKernelGetProcessTimeWide() - start;
    } else
#endif
    for (unsigned y = 0; y < height; ++y)
        std::memcpy(destination + y * stride, source + y * pitch, w * 2);
    const float scale = fit_display ? std::min(960.f / w, 544.f / height) : 3.f;
    const auto draw_start = sceKernelGetProcessTimeWide();
    cost.upload += draw_start - upload_start;
    vita2d_start_drawing();
    vita2d_clear_screen();
    vita2d_draw_texture_scale(target, (960 - w * scale) / 2, (544 - height * scale) / 2,
                             scale, scale);
#ifdef GPSP_WIDESCREEN
    if (use_canvas) {
        const float border = cinematic.width() * scale;
        if (border > 0) {
            const float left = (960 - w * scale) / 2, top = (544 - height * scale) / 2;
            vita2d_draw_rectangle(left, top, border, height * scale, RGBA8(0, 0, 0, 255));
            vita2d_draw_rectangle(960 - left - border, top, border, height * scale, RGBA8(0, 0, 0, 255));
        }
    }
#endif
    vita2d_end_drawing();
    const auto present_start = sceKernelGetProcessTimeWide();
    cost.draw += present_start - draw_start;
    vita2d_swap_buffers();
    cost.present += sceKernelGetProcessTimeWide() - present_start;
    rendered = true;
}

std::size_t audio_batch(const std::int16_t* samples, std::size_t frames) {
    if (frames && !audio_this_frame) {
        const auto now = sceKernelGetProcessTimeWide();
        if (last_audio_production) worst_production_gap = std::max(worst_production_gap, now - last_audio_production);
        last_audio_production = now;
        audio_this_frame = true;
    }
    audio.push(samples, frames);
    return frames;
}

void audio_sample(std::int16_t left, std::int16_t right) {
    const std::int16_t frame[]{left, right};
    audio_batch(frame, 1);
}

void poll_input() {
    static bool scaling_held;
    SceCtrlData pad{};
    buttons = 0;
    if (sceCtrlPeekBufferPositive(0, &pad, 1) <= 0) return;
    const auto pressed = [&](unsigned key) { return (pad.buttons & key) != 0; };
    const auto map = [&](unsigned id, bool down) { if (down) buttons |= 1u << id; };
    const bool triangle = pressed(SCE_CTRL_TRIANGLE);
    if (triangle && pressed(SCE_CTRL_START) && pressed(SCE_CTRL_SELECT)) { quit = true; return; }
    if (triangle && !scaling_held) fit_display = !fit_display;
    scaling_held = triangle;
#ifdef GPSP_WIDESCREEN
    static bool wide_held;
    const bool square = pressed(SCE_CTRL_SQUARE);
    if (square && !wide_held && wide_texture) {
        display_mode = display_mode == m3wide::Mode::enhanced ? m3wide::Mode::normal : m3wide::Mode::enhanced;
    }
    wide_held = square;
#endif
    map(RETRO_DEVICE_ID_JOYPAD_A, pressed(SCE_CTRL_CROSS));
    map(RETRO_DEVICE_ID_JOYPAD_B, pressed(SCE_CTRL_CIRCLE));
    map(RETRO_DEVICE_ID_JOYPAD_START, pressed(SCE_CTRL_START));
    map(RETRO_DEVICE_ID_JOYPAD_SELECT, pressed(SCE_CTRL_SELECT));
    map(RETRO_DEVICE_ID_JOYPAD_UP, pressed(SCE_CTRL_UP) || pad.ly < 64);
    map(RETRO_DEVICE_ID_JOYPAD_DOWN, pressed(SCE_CTRL_DOWN) || pad.ly > 192);
    map(RETRO_DEVICE_ID_JOYPAD_LEFT, pressed(SCE_CTRL_LEFT) || pad.lx < 64);
    map(RETRO_DEVICE_ID_JOYPAD_RIGHT, pressed(SCE_CTRL_RIGHT) || pad.lx > 192);
    map(RETRO_DEVICE_ID_JOYPAD_L, pressed(SCE_CTRL_LTRIGGER));
    map(RETRO_DEVICE_ID_JOYPAD_R, pressed(SCE_CTRL_RTRIGGER));
}

std::int16_t input_state(unsigned port, unsigned device, unsigned, unsigned id) {
    if (port != 0 || device != RETRO_DEVICE_JOYPAD) return 0;
    if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return static_cast<std::int16_t>(buttons);
    return id < 16 && (buttons & (1u << id)) != 0;
}

int power_event(int, int, int flags, void*) {
    if (flags & (SCE_POWER_CB_APP_SUSPEND | SCE_POWER_CB_SYSTEM_SUSPEND)) {
        paused = true;
        pause_changed = true;
    }
    if (flags & (SCE_POWER_CB_APP_RESUME | SCE_POWER_CB_SYSTEM_RESUME)) {
        paused = false;
        pause_changed = true;
    }
    return 0;
}

void play() {
    storage.start();
    if (storage.thread < 0) vita::startup_checkpoint("storage worker unavailable");
    const auto callback = sceKernelCreateCallback("gpSP power", 0, power_event, nullptr);
    const int power_slot = callback < 0 ? callback : scePowerRegisterCallback(callback);
    if (power_slot < 0) std::fprintf(stderr, "power callback registration failed: %08x\n", unsigned(power_slot));
    auto deadline = sceKernelGetProcessTimeWide();
    auto log_start = deadline;
    auto save_time = deadline;
    auto batch_start = translated_frames;
    unsigned frames = 0;
    std::uint64_t fractional = 0;
    while (!quit) {
        sceKernelCheckCallback();
        SceAppMgrSystemEvent event{};
        if (sceAppMgrReceiveSystemEvent(&event) >= 0 && event.systemEvent == SCE_APPMGR_SYSTEMEVENT_ON_RESUME) {
            paused = false;
            pause_changed = true;
        }
        if (pause_changed) {
            pause_changed = false;
            storage.drain();
            flush_save(battery);
            if (paused) audio.pause();
            else {
                audio.close();
                audio.open(audio_rate);
            }
            deadline = log_start = save_time = sceKernelGetProcessTimeWide();
            batch_start = translated_frames;
            frames = 0;
            fractional = 0;
            last_audio_production = 0;
            vita::startup_checkpoint(paused ? "suspended" : "resumed");
        }
        if (paused) { sceKernelDelayThreadCB(10000); continue; }

#ifdef GPSP_WIDESCREEN
        m3wide::gpsp_wide_enabled = wide_texture && cinematic.prepare_margins();
        m3wide::gpsp_wide_allow_actors = m3wide::gpsp_wide_enabled;
        m3wide::gpsp_wide_scanlines = m3wide::gpsp_wide_render_us = 0;
        if (m3wide::gpsp_wide_enabled) {
            m3wide::gpsp_wide_measure = (wide_frame_clock++ % 60) == 0;
        }
#endif
        audio_this_frame = false;
        cost = {};
        const auto frame_start = sceKernelGetProcessTimeWide();
        retro_run();
        const auto audio_start = sceKernelGetProcessTimeWide();
        audio.end_frame();
        const auto end = sceKernelGetProcessTimeWide();
        cost.audio = end - audio_start;
        cost.total = end - frame_start;
        cost.cpu = (audio_start - frame_start) - cost.wait - cost.upload - cost.draw - cost.present;
        cost.wake_late = previous_wake_late;
        if (cost.total + cost.wake_late > longest.total + longest.wake_late) longest = cost;
        ++frames;
        const auto now = sceKernelGetProcessTimeWide();
        if (storage.thread >= 0 && !storage.busy.load(std::memory_order_acquire)) {
            storage.log[0] = 0;
            storage.save_pending = false;
            if (now - save_time >= 1000000) {
                save_time = now;
                if (std::memcmp(saved.data(), battery, save_size) != 0) {
                    std::memcpy(storage.snapshot.data(), battery, save_size);
                    storage.save_pending = true;
                }
            }
            if (now - log_start >= 2000000) {
                if (auto* output = fmemopen(storage.log.data(), storage.log.size(), "w")) {
                    std::fprintf(output, "fps=%.3f arm_dynarec=%s translated_frames=%llu\n",
                        frames * 1000000.0 / (now - log_start), translated_frames > batch_start ? "active" : "inactive",
                        static_cast<unsigned long long>(translated_frames - batch_start));
                    audio.log(output);
                    std::fprintf(output, "pacing audio_max_gap_us=%llu late_frames=%llu rebases=%llu\n",
                                 static_cast<unsigned long long>(worst_production_gap),
                                 static_cast<unsigned long long>(late_frames), static_cast<unsigned long long>(pacing_rebases));
                    worst_production_gap = late_frames = pacing_rebases = 0;
#ifdef GPSP_WIDESCREEN
                    std::fprintf(output, "display_mode=%s ", m3wide::mode_name(display_mode));
                    std::fprintf(output, "border_px=%.1f measured_ppu_frames=%u ", cinematic.width(), measured_frames);
                    m3wide::log_forced(output, extended_frames, extra_ppu_us, widescreen_us);
                    extended_frames = extra_ppu_us = widescreen_us = measured_frames = 0;
                    m3wide::log_actors(output);
#endif
                    std::fprintf(output, "slowest_frame_us=%u cpu=%u gpu_wait=%u upload=%u draw=%u present=%u audio_end=%u vm_sync=%u vm_sync_calls=%u wake_late=%u\n",
                                 longest.total, longest.cpu, longest.wait, longest.upload, longest.draw,
                                 longest.present, longest.audio, longest.cache, longest.cache_calls, longest.wake_late);
                    std::fprintf(output, "storage last_save_us=%u last_log_us=%u main_service_max_us=%u\n",
                                 storage.save_us.load(std::memory_order_relaxed),
                                 storage.log_us.load(std::memory_order_relaxed), longest_service_us);
                    std::fclose(output);
                    longest_service_us = 0;
                    longest = {};
                    log_start = now;
                    batch_start = translated_frames;
                    frames = 0;
                }
            }
            if (storage.log[0] || storage.save_pending) storage.submit();
        } else if (storage.thread < 0 && now - save_time >= 1000000) {
            flush_save(battery);
            save_time = now;
        }
        fractional += frame_ticks * 1000000;
        deadline += fractional / clock_hz;
        fractional %= clock_hz;
        const auto after = sceKernelGetProcessTimeWide();
        longest_service_us = std::max(longest_service_us, static_cast<unsigned>(after - end));
        previous_wake_late = 0;
        if (deadline > after) {
            auto wake = after;
            do {
                sceKernelDelayThreadCB(static_cast<unsigned>(deadline - wake));
                wake = sceKernelGetProcessTimeWide();
            } while (wake < deadline && !pause_changed);
            if (wake > deadline) previous_wake_late = wake - deadline;
        }
        else {
            ++late_frames;
            constexpr auto frame_us = frame_ticks * 1000000 / clock_hz;
            if (after - deadline > 2 * frame_us) {
                deadline = after - frame_us;
                ++pacing_rebases;
            }
        }
    }
    storage.stop();
    if (power_slot >= 0) scePowerUnregisterCallback(callback);
    if (callback >= 0) sceKernelDeleteCallback(callback);
}
} // namespace

#ifdef GPSP_WIDESCREEN
extern "C" unsigned gpsp_wide_clock() { return static_cast<unsigned>(sceKernelGetProcessTimeWide()); }
#endif

extern "C" int getVMBlock() {
    constexpr unsigned alignment = 1024 * 1024;
    const unsigned size = (static_cast<unsigned>(_newlib_vm_size_user) + alignment - 1) & ~(alignment - 1);
    vm_block = sceKernelAllocMemBlockForVM("gpSP translation cache", size);
    std::fprintf(stderr, "gpSP VM cache bytes=%u result=%08x\n", size, unsigned(vm_block));
    return vm_block;
}

extern "C" int __wrap_sceKernelOpenVMDomain() {
    const int status = __real_sceKernelOpenVMDomain();
    vm_open = status >= 0;
    if (!vm_open) std::fprintf(stderr, "gpSP VM domain open failed: %08x\n", unsigned(status));
    return status;
}

extern "C" unsigned __wrap_execute_arm_translate(unsigned cycles) {
    ++translated_frames;
    return __real_execute_arm_translate(cycles);
}

extern "C" int __real_sceKernelSyncVMDomain(SceUID block, void* address, SceSize size);
extern "C" int __wrap_sceKernelSyncVMDomain(SceUID block, void* address, SceSize size) {
    const auto start = sceKernelGetProcessTimeWide();
    const int result = __real_sceKernelSyncVMDomain(block, address, size);
    cost.cache += sceKernelGetProcessTimeWide() - start;
    ++cost.cache_calls;
    return result;
}

int main() {
    vita::start_log(log_path);
    if (!validate(rom, 32 * 1024 * 1024, 0xe73b0f7d) || !validate(bios, 16384, 0x81977335)) return 1;
    retro_set_environment(environment);
    retro_set_video_refresh(video);
    retro_set_audio_sample(audio_sample);
    retro_set_audio_sample_batch(audio_batch);
    retro_set_input_poll(poll_input);
    retro_set_input_state(input_state);
    retro_init();
    const retro_game_info game{rom, nullptr, 0, nullptr};
    const bool loaded = vm_open && retro_load_game(&game);
    int result = 1;
    if (loaded && dynarec_enable) {
        retro_system_av_info info{};
        retro_get_system_av_info(&info);
        audio_rate = static_cast<unsigned>(info.timing.sample_rate);
        battery = static_cast<std::uint8_t*>(retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
        if (battery && retro_get_memory_size(RETRO_MEMORY_SAVE_RAM) >= save_size) {
            std::memcpy(saved.data(), battery, save_size);
            if (!load_save(save) && !load_save(previous_save) &&
                !load_save("ux0:data/mother3/mother3.srm") && !load_save("ux0:data/mother3/mother3.sav"))
                std::memcpy(saved.data(), battery, save_size);
            graphics_ready = vita2d_init_advanced(64 * 1024) == 1;
            if (graphics_ready) texture = vita2d_create_empty_texture_format(width, height, SCE_GXM_TEXTURE_FORMAT_R5G6B5);
            if (texture && audio.open(audio_rate)) {
                vita2d_set_clear_color(0xff000000u);
                vita2d_set_vblank_wait(0);
                vita2d_texture_set_filters(texture, SCE_GXM_TEXTURE_FILTER_POINT, SCE_GXM_TEXTURE_FILTER_POINT);
#ifdef GPSP_WIDESCREEN
                wide_texture = vita2d_create_empty_texture_format(m3wide::wide_width, height, SCE_GXM_TEXTURE_FORMAT_R5G6B5);
                if (wide_texture) vita2d_texture_set_filters(wide_texture, SCE_GXM_TEXTURE_FILTER_POINT, SCE_GXM_TEXTURE_FILTER_POINT);
                else {
                    display_mode = m3wide::Mode::normal;
                    m3wide::gpsp_wide_enabled = 0;
                    vita::startup_checkpoint("wide texture allocation failed");
                }
#endif
                sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
                std::fprintf(stderr, "gpSP ARM dynarec enabled; core_fps=%.6f source_audio_hz=%u\n",
                             info.timing.fps, audio_rate);
                play();
                flush_save(battery);
                result = 0;
            }
        }
    }
    if (result != 0) vita::startup_checkpoint("startup failed: core, dynarec, video, audio or battery memory unavailable");
    audio.close();
    if (graphics_ready) {
        vita2d_wait_rendering_done();
        if (texture) vita2d_free_texture(texture);
#ifdef GPSP_WIDESCREEN
        if (wide_texture) vita2d_free_texture(wide_texture);
#endif
        vita2d_fini();
    }
    if (loaded) retro_unload_game();
    retro_deinit();
    if (vm_block >= 0) {
        if (vm_open) sceKernelCloseVMDomain();
        sceKernelFreeMemBlock(vm_block);
    }
    return result;
}
