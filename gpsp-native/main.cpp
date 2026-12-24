// SPDX-License-Identifier: GPL-2.0-only
#include "diagnostic_log.h"
#include "audio_output.h"
#include "media.h"
#include "touch_input.h"
#include "frameskip.h"
#include "auto_resume.h"
#ifdef GPSP_WIDESCREEN
extern "C" {
void m3_display_init();
void m3_display_fini();
bool m3_display_draw(const vita2d_texture*,float,float,float,unsigned,bool,unsigned);
void gpsp_frontend_skip_frame(int skip);
extern unsigned gpsp_frontend_native_us,gpsp_frontend_audio_us;
unsigned m3_gxm_failures();
}
#endif
#include "quick_menu.h"
#include "localization.h"
#include "persistence.h"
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
char directory[192] = "ux0:data/mother3";
constexpr char rom[] = "ux0:data/mother3/mother3.gba";
constexpr char bios[] = "ux0:data/mother3/gba_bios.bin";
char save[256] = "ux0:data/mother3/mother3-gpsp.sav";
char previous_save[256] = "ux0:data/mother3/mother3-gpsp.sav.bak";
char pending_save[256] = "ux0:data/mother3/mother3-gpsp.sav.tmp";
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
vita2d_texture* last_texture;
unsigned last_width=240;
float last_border, current_fps;
quick::Menu menu;
quick::ChordInput hotkey;
bool suppress_input, menu_audio, menu_save_pending;
bool intro_skip_held;
bool fast_forward=false, speed_changed=false, present_guest_frame=true;
bool fast_audio_live=false,fast_audio_failed=false;
front::PresentationClock presentation_clock;
front::AchievedSpeed achieved_speed;
front::FastFrameskip fast_frameskip;
front::AutoResumeClock resume_clock;
bool render_guest_frame=true;
std::uint64_t core_rendered=0,core_skipped=0;
bool previous_menu_open=false;
unsigned touch_left_gestures=0,touch_right_gestures=0,speed_changes=0;
std::uint64_t guest_presented=0,skipped_presentations=0;
void set_fast_forward(bool enabled) {
    if (fast_forward==enabled) return;
    fast_forward=enabled; speed_changed=true; ++speed_changes;
    front::reset_touch();
    fast_frameskip.reset();
}
unsigned previous_pad;
quick::Action menu_action=quick::Action::none;
bool have_field_edges;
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
struct DrawPoolStats {
    unsigned capacity=0,remaining=0,peak=0,editor_peak=0,editor_draw_peak=0,transition_peak=0,editor_frames=0;
    void log(char* output,std::size_t size) const {
        l10n::format(output,size,"drawing_pool capacity=%u remaining=%u peak=%u editor_peak=%u editor_draw_peak=%u transition_peak=%u editor_frames=%u failures=%u\n",
            capacity,remaining,peak,editor_peak,editor_draw_peak,transition_peak,editor_frames,
#ifdef GPSP_WIDESCREEN
            m3_gxm_failures()
#else
            0u
#endif
        );
    }
} draw_pool;
std::uint64_t next_pool_log=0;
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
    std::array<char, 16384> log{};
    std::atomic<bool> busy{false}, stopping{false};
    bool save_pending = false;
    std::atomic<unsigned> save_us{0}, log_us{0}, log_batches{0}, log_errors{0};
    std::atomic<bool> automatic_enabled{true};
    persistence::Job job;
    bool job_ready=false;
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
                    const bool written=std::fputs(self.log.data(), file)>=0;
                    const bool closed=std::fclose(file)==0;
                    (written && closed ? self.log_batches : self.log_errors).fetch_add(1,std::memory_order_relaxed);
                } else self.log_errors.fetch_add(1,std::memory_order_relaxed);
                self.log_us.store(sceKernelGetProcessTimeWide() - start, std::memory_order_relaxed);
            }
            if (self.job_ready) {
                self.job.run();
                if (self.job.automatic) {
                    if (auto* file=std::fopen(log_path,"a")) {
                        std::fprintf(file,"auto-resume action=%s success=%u serialize_us=%u pack_us=%u io_us=%u bytes=%u\n",
                            self.job.action==quick::Action::save?"checkpoint":"validate",unsigned(self.job.success),
                            self.job.serialize_us,self.job.pack_us,self.job.io_us,unsigned(self.job.state.size()));
                        std::fclose(file);
                    }
                }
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
diagnostic::Events diagnostic_events;
front::GpuBoost gpu_boost(scePowerGetGpuClockFrequency,scePowerSetGpuClockFrequency,
    [](const char* event,int requested,int actual,int result,int owned) {
        diagnostic_events.add("gpu_clock event=%s requested_mhz=%d actual_mhz=%d result=%08x owned=%d\n",
                              event,requested,actual,unsigned(result),owned);
    });
bool gpu_ui_ready=false;
void sync_gpu_boost() {
    if(paused)return;
    if(const int answer=menu.take_gpu_decision())gpu_boost.answer(answer>0);
    gpu_boost.configure(menu.settings.shader,menu.settings.gpu_boost);
    if(gpu_ui_ready&&gpu_boost.pending())menu.ask_gpu_boost(gpu_boost.actual(),gpu_boost.recommendation());
}


struct FrameCost {
    unsigned cpu, wait, upload, draw, present, audio, cache, cache_calls, wake_late, total, resample;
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
        *static_cast<const char**>(data) = "ux0:data/mother3";
        return true;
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

void present() {
    auto* target=last_texture;
    const auto w=last_width;
    const float game_scale = fit_display ? std::min(960.f / w, 544.f / height) : 3.f;
    const float preview_scale=std::min(490.f/w,300.f/height);
    const float layout=menu.integrated();
    const float editor=menu.editor_blend();
    const float scale=(game_scale+(preview_scale-game_scale)*layout)*(1-editor)+game_scale*.625f*editor;
    const float center=480-184*menu.slide();
    const float left=(center+(273-center)*layout)*(1-editor)+324*editor-w*scale/2;
    const float top=(272+(270-272)*layout)*(1-editor)+266*editor-height*scale/2;
    const auto draw_start = sceKernelGetProcessTimeWide();

    vita2d_start_drawing();
    vita2d_clear_screen();
    menu.draw_preview(false,left,top,w*scale,height*scale);
    if (target) {
#ifdef GPSP_WIDESCREEN
        if (!m3_display_draw(target,left,top,scale,menu.settings.shader,menu.settings.gba_color,
                             menu.settings.shader_intensity))
#endif
            vita2d_draw_texture_scale(target,left,top,scale,scale);
    }
    const float border=last_border*scale;
    if (border>0) {
        vita2d_draw_rectangle(left,top,border,height*scale,RGBA8(0,0,0,255));
        vita2d_draw_rectangle(left+w*scale-border,top,border,height*scale,RGBA8(0,0,0,255));
    }
    menu.draw_preview(true,left,top,w*scale,height*scale);
    const auto before_menu=vita2d_pool_free_space();
    menu.draw();
    menu.draw_feedback();
    menu.draw_auto_save();
    draw_pool.remaining=vita2d_pool_free_space();
    const auto used=draw_pool.capacity>draw_pool.remaining?draw_pool.capacity-draw_pool.remaining:0;
    draw_pool.peak=std::max(draw_pool.peak,used);
    if (menu.editor_blend()>.001f) {
        ++draw_pool.editor_frames;
        draw_pool.editor_peak=std::max(draw_pool.editor_peak,used);
        draw_pool.editor_draw_peak=std::max(draw_pool.editor_draw_peak,before_menu-draw_pool.remaining);
        if (menu.editor_transitioning()) draw_pool.transition_peak=std::max(draw_pool.transition_peak,used);
    }
    menu.draw_fps(current_fps);
    menu.draw_speed();
    vita2d_end_drawing();
    const auto present_start = sceKernelGetProcessTimeWide();
    cost.draw += present_start - draw_start;
    vita2d_swap_buffers();
    cost.present += sceKernelGetProcessTimeWide() - present_start;
    rendered = true;
}

void video(const void* pixels, unsigned w, unsigned h, std::size_t pitch) {
    if (w != width || h != height || pitch < width * 2) return;
    present_guest_frame=pixels && (!fast_forward || menu.settings.fast_frameskip!=2 ||
        presentation_clock.due(sceKernelGetProcessTimeWide()));
    auto* target = texture;
#ifdef GPSP_WIDESCREEN
    const bool use_canvas = wide_texture != nullptr;
    const float previous_border=cinematic.width();
    const auto signal = m3wide::cinematic_signal(pixels!=nullptr);
    if (use_canvas) cinematic.update(signal, sceKernelGetProcessTimeWide(), display_mode == m3wide::Mode::enhanced,
                                    menu.settings.borders,pixels!=nullptr,fast_forward ? menu.settings.fast_speed : 1);
#endif
#ifdef GPSP_WIDESCREEN
    // Event-only tracing is automatic in this local diagnostic build.
    {
        const auto state=m3wide::render_debug();
        const unsigned flags=unsigned(state.eligible)|(unsigned(state.margins_valid)<<1)|
            (unsigned(state.sunflower)<<2)|(unsigned(signal.ready)<<3)|(unsigned(signal.cue)<<4)|
            (unsigned(signal.pause)<<5)|(unsigned(signal.battle)<<6)|(unsigned(signal.immediate)<<7)|
            (unsigned(signal.scripted)<<8)|(unsigned(signal.exploration)<<9)|(unsigned(signal.playable)<<10)|
            (unsigned(state.camera_snap)<<11)|(unsigned(state.mixed_frame)<<12)|(unsigned(state.room_current)<<13)|
            (unsigned(state.uses_field)<<14)|(unsigned(cinematic.closing())<<15)|(unsigned(signal.render_gap)<<16)|
            (unsigned(signal.encounter)<<17)|(unsigned(signal.encounter_flash)<<18);
        const unsigned endpoint=cinematic.width()==0?0:cinematic.width()==float(m3wide::margin)?2:1;
        static unsigned previous_flags=~0u,previous_endpoint=~0u,previous_map=~0u,previous_mode=~0u,previous_pending=0,previous_epoch=~0u;
        static const char* previous_reason="";
        const bool policy_changed=((flags^previous_flags)&(1u<<15)) || endpoint!=previous_endpoint ||
            state.map!=previous_map || state.mode!=previous_mode || state.room_epoch!=previous_epoch ||
            std::strcmp(previous_reason,cinematic.reason());
        if(policy_changed || (pixels && (flags!=previous_flags || state.empty_pending!=previous_pending))){
            diagnostic_events.add("border_event frame=%u map=%04x game=%u engine=%u motion=%s target=%s reason=%s border=%.2f->%.2f eligible=%u ready=%u gap=%u cue=%u scripted=%u explore=%u playable=%u immediate=%u camera_snap=%u uses_field=%u mixed=%u epochs=%u/%u scanlines=%u layers=%x required=%x pending_empty=%x margins_valid=%u sunflower=%u pause=%u battle=%u encounter=%u flash=%u encounter_y=%u battle_rows=%u rendered=%u\n",
                wide_frame_clock,state.map,state.mode,state.engine,cinematic.width()>previous_border?"closing":cinematic.width()<previous_border?"opening":"hold",cinematic.closing()?"native":"wide",cinematic.reason(),
                previous_border,cinematic.width(),unsigned(state.eligible),unsigned(signal.ready),unsigned(signal.render_gap),
                unsigned(signal.cue),unsigned(signal.scripted),unsigned(signal.exploration),unsigned(signal.playable),unsigned(signal.immediate),
                unsigned(state.camera_snap),unsigned(state.uses_field),unsigned(state.mixed_frame),state.frame_epoch,state.room_epoch,
                m3wide::gpsp_wide_scanlines,state.layers,(io_registers[0]>>8)&14,state.empty_pending,unsigned(state.margins_valid),unsigned(state.sunflower),unsigned(signal.pause),unsigned(signal.battle),unsigned(signal.encounter),unsigned(signal.encounter_flash),signal.encounter_scanline,signal.battle_scanlines,unsigned(pixels!=nullptr));
            previous_flags=flags;previous_endpoint=endpoint;previous_map=state.map;previous_mode=state.mode;
            previous_pending=state.empty_pending;previous_reason=cinematic.reason();previous_epoch=state.room_epoch;
        }
    }
#endif
    if (!pixels) { ++core_skipped; ++skipped_presentations; return; }
    ++core_rendered;
#ifdef GPSP_WIDESCREEN

    const bool showing_edges = use_canvas && cinematic.width() < float(m3wide::margin);
    // The menu can replace the GBA tilemaps before the closing animation ends.
    // Keep the preceding gameplay strips in the same texture until masked.
    const bool keep_pause_edges = showing_edges && signal.pause && !signal.ready && have_field_edges;
    have_field_edges = showing_edges && (keep_pause_edges || (signal.ready && !signal.battle));
    const m3wide::Memory memory{ewram, vram, palette_ram_converted, io_registers, oam_ram};
    static std::array<std::uint16_t,m3wide::wide_width*height> fast_canvas;
    static bool fast_canvas_ready=false;
    if (!fast_forward) fast_canvas_ready=false;
    if (use_canvas) {
        w = m3wide::wide_width;
        target = wide_texture;
        if (m3wide::gpsp_wide_measure && m3wide::gpsp_wide_scanlines == height) {
            extra_ppu_us += m3wide::gpsp_wide_render_us;
            ++measured_frames;
        }
        if (showing_edges) ++extended_frames;
        if (fast_forward) {
            const auto start=sceKernelGetProcessTimeWide();
            if (!fast_canvas_ready) {
                const auto* old=static_cast<const std::uint8_t*>(vita2d_texture_get_datap(target));
                const auto stride=vita2d_texture_get_stride(target);
                for (unsigned y=0;y<height;++y)
                    std::memcpy(fast_canvas.data()+y*m3wide::wide_width,old+y*stride,m3wide::wide_width*2);
                fast_canvas_ready=true;
            }
            widescreen.forced_into(fast_canvas.data(),m3wide::wide_width,pixels,pitch,memory,keep_pause_edges);
            widescreen_us+=sceKernelGetProcessTimeWide()-start;
        }
    }
#endif
    if (!present_guest_frame) {
        ++skipped_presentations;
        return;
    }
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
        if (fast_forward) {
            for (unsigned y=0;y<height;++y)
                std::memcpy(destination+y*stride,fast_canvas.data()+y*m3wide::wide_width,m3wide::wide_width*2);
        } else widescreen.forced_into(reinterpret_cast<std::uint16_t*>(destination), stride / 2, pixels, pitch,
                                      memory, keep_pause_edges);
        widescreen_us += sceKernelGetProcessTimeWide() - start;
    } else
#endif
    for (unsigned y = 0; y < height; ++y)
        std::memcpy(destination + y * stride, source + y * pitch, w * 2);
    last_texture=target;
    last_width=w;
    last_border=0;
#ifdef GPSP_WIDESCREEN
    if (use_canvas) last_border=cinematic.width();
#endif
    cost.upload += sceKernelGetProcessTimeWide()-upload_start;
    present();
    ++guest_presented;
}

std::size_t audio_batch(const std::int16_t* samples, std::size_t frames) {
    if (fast_forward && !fast_audio_live) return frames;
    if (frames && !audio_this_frame) {
        const auto now = sceKernelGetProcessTimeWide();
        if (last_audio_production) worst_production_gap = std::max(worst_production_gap, now - last_audio_production);
        last_audio_production = now;
        audio_this_frame = true;
    }
#ifdef GPSP_WIDESCREEN
    const bool sample=m3wide::gpsp_wide_measure;
#else
    const bool sample=false;
#endif
    const auto began=sample?sceKernelGetProcessTimeWide():0;
    audio.push(samples, frames);
    if (sample) cost.resample+=sceKernelGetProcessTimeWide()-began;
    return frames;
}

void audio_sample(std::int16_t left, std::int16_t right) {
    const std::int16_t frame[]{left, right};
    audio_batch(frame, 1);
}

void apply_settings() {
    l10n::select(menu.settings.interface_language(roms::active?unsigned(roms::active->language):0),roms::active?roms::active->language:roms::Language::en);
    if(gpu_ui_ready)sync_gpu_boost();
    resume_clock.set_interval(menu.settings.auto_interval);
    storage.automatic_enabled.store(menu.settings.auto_resume!=0,std::memory_order_release);
    if (!menu.settings.auto_resume) resume_clock.reset();
    fit_display=menu.settings.fullscreen;
    const unsigned volume=menu.settings.mute?0:menu.settings.volume;
    audio.set_volume(fast_forward?volume*menu.settings.fast_volume/100:volume);
#ifdef GPSP_WIDESCREEN
    display_mode=menu.settings.enhanced && roms::active && roms::active->profile ? m3wide::Mode::enhanced : m3wide::Mode::normal;
#endif
    const auto filter=menu.settings.linear ? SCE_GXM_TEXTURE_FILTER_LINEAR : SCE_GXM_TEXTURE_FILTER_POINT;
    vita2d_texture_set_filters(texture,filter,filter);
#ifdef GPSP_WIDESCREEN
    if (wide_texture) vita2d_texture_set_filters(wide_texture,filter,filter);
#endif
}

void frontend_shortcut(front::Shortcut action) {
    using A=front::Shortcut;
    bool changed=false;
    switch (action) {
    case A::none: return;
    case A::menu: menu.open_page(quick::Page::home); break;
    case A::fast_forward: set_fast_forward(!fast_forward); menu.notify(fast_forward?"@fast_forward_on":"@normal_speed"); break;
    case A::fast_speed: {
        menu.settings.fast_speed=2+(menu.settings.fast_speed-1)%4;
        if (fast_forward) speed_changed=true;
        changed=true;
        char value[48]; l10n::format(value,sizeof value,"@fast_forward_limit",unsigned(menu.settings.fast_speed));
        menu.notify(value); break;
    }
    case A::widescreen: menu.settings.enhanced^=1; changed=true; menu.notify(menu.settings.enhanced?"@enhanced_display":"@normal_display"); break;
    case A::scale: menu.settings.fullscreen^=1; changed=true; menu.notify("@screen_scale_changed"); break;
    case A::shader: menu.settings.shader=front::cycle_shader(menu.settings.shader); changed=true; menu.notify("@shader_changed"); break;
    case A::color: menu.settings.gba_color^=1; changed=true; menu.notify(menu.settings.gba_color?"@gba_color_correction_on":"@gba_color_correction_off"); break;
    case A::audio: menu.settings.mute^=1; changed=true; menu.notify(menu.settings.mute?"@audio_muted":"@audio_unmuted"); break;
    case A::save_menu: menu.open_page(quick::Page::save); break;
    case A::load_menu: menu.open_page(quick::Page::load); break;
    case A::quick_save:
        if (storage.thread<0 || storage.busy.load(std::memory_order_acquire) || storage.job_ready)
            menu.notify("@storage_busy_try_again");
        else { menu_action=quick::Action::quick_save; menu.notify("@saving_quick_state"); }
        break;
    case A::quick_load: menu.confirm_quick_load(); break;
    case A::fps: menu.settings.fps^=1; changed=true; menu.notify(menu.settings.fps?"@fps_display_on":"@fps_display_off"); break;
    default: return;
    }
    if (changed) { menu.dirty=true; apply_settings(); }
    if (menu.open) { set_fast_forward(false); front::reset_touch(); suppress_input=true; buttons=0; }
}

void poll_input() {
    SceCtrlData pad{};
    buttons=0;
    if (sceCtrlPeekBufferPositive(0,&pad,1)<=0) return;
    if (intro_skip_held) {
        intro_skip_held=pad.buttons!=0;
        return;
    }
    bool toggle;
    const auto physical=hotkey.update(pad.buttons,toggle);
    const auto pressed=physical&~previous_pad;
    previous_pad=physical;
    if (toggle) {
        menu.toggle(); menu.cancel_touch(); front::reset_touch(); suppress_input=true; return;
    }
    const auto touch_now=sceKernelGetProcessTimeWide();
    const auto touch=front::poll_touch(touch_now);
    if (!menu.settings.touchscreen) menu.cancel_touch();
    if (menu.open || menu.position>0 || menu_audio) {
        if (!suppress_input) {
            const auto before=menu.settings;
            const bool capturing=menu.capture_buttons(pad.buttons);
            const auto action=capturing?quick::Action::none:menu.input(pressed);
            if (action!=quick::Action::none && menu_action==quick::Action::none) menu_action=action;
            if (pressed) {
                front::reset_touch(); menu.cancel_touch();
            } else {
                const auto touch_action=menu.touch(touch);
                if (touch_action!=quick::Action::none && menu_action==quick::Action::none) menu_action=touch_action;
            }
            if (std::memcmp(&before,&menu.settings,sizeof before)) apply_settings();
        }
        if (!pad.buttons) suppress_input=false;
        menu.scroll_input(suppress_input?0:pad.buttons,suppress_input?0:int(pad.ly)-128);
        return;
    }
    if (menu.settings.touch_shortcuts) {
        const auto shortcut=front::gameplay_shortcut(touch,menu.settings.touch,touch_now);
        if (shortcut.action!=front::Shortcut::none) {
            if (shortcut.zone==0) ++touch_left_gestures; else ++touch_right_gestures;
            frontend_shortcut(shortcut.action);
            return;
        }
    }
    if (suppress_input) {
        if (!pad.buttons && std::abs(int(pad.lx)-128)<menu.settings.deadzone &&
            std::abs(int(pad.ly)-128)<menu.settings.deadzone) suppress_input=false;
        return;
    }
    const auto mapped=[&](unsigned i) { return quick::physical[menu.settings.mapping[i]]; };
    const bool right_shortcut=menu.settings.shortcuts &&
        (pad.rx < 40 || pad.rx > 216);
    static bool right_held=false;
    if ((pressed&mapped(10)) || (right_shortcut&&!right_held&&(pad.rx<40)==(menu.settings.shortcuts==1))) {
        frontend_shortcut(front::Shortcut::widescreen);
    }
    if ((pressed&mapped(11)) || (right_shortcut&&!right_held&&(pad.rx>216)==(menu.settings.shortcuts==1))) {
        frontend_shortcut(front::Shortcut::scale);
    }
    right_held=right_shortcut;
    constexpr unsigned ids[]{RETRO_DEVICE_ID_JOYPAD_A,RETRO_DEVICE_ID_JOYPAD_B,
        RETRO_DEVICE_ID_JOYPAD_START,RETRO_DEVICE_ID_JOYPAD_SELECT,RETRO_DEVICE_ID_JOYPAD_UP,
        RETRO_DEVICE_ID_JOYPAD_DOWN,RETRO_DEVICE_ID_JOYPAD_LEFT,RETRO_DEVICE_ID_JOYPAD_RIGHT,
        RETRO_DEVICE_ID_JOYPAD_L,RETRO_DEVICE_ID_JOYPAD_R};
    // Every matching action fires, including when a frontend shortcut shares it.
    for (unsigned i=0;i<10;++i) if (physical&mapped(i)) buttons|=1u<<ids[i];
    if (menu.settings.analog) {
        const int deadzone=menu.settings.deadzone;
        if (128-int(pad.ly)>=deadzone) buttons|=1u<<RETRO_DEVICE_ID_JOYPAD_UP;
        if (int(pad.ly)-128>deadzone) buttons|=1u<<RETRO_DEVICE_ID_JOYPAD_DOWN;
        if (128-int(pad.lx)>=deadzone) buttons|=1u<<RETRO_DEVICE_ID_JOYPAD_LEFT;
        if (int(pad.lx)-128>deadzone) buttons|=1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT;
    }
}

std::int16_t input_state(unsigned port, unsigned device, unsigned, unsigned id) {
    if (port != 0 || device != RETRO_DEVICE_JOYPAD) return 0;
    if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return static_cast<std::int16_t>(buttons);
    return id < 16 && (buttons & (1u << id)) != 0;
}

int power_event(int, int, int flags, void*) {
    if (flags & (SCE_POWER_CB_APP_SUSPEND | SCE_POWER_CB_SYSTEM_SUSPEND)) {
        gpu_boost.suspend();
        menu.cancel_gpu_prompt();
        paused = true;
        pause_changed = true;
    }
    if (flags & (SCE_POWER_CB_APP_RESUME | SCE_POWER_CB_SYSTEM_RESUME)) {
        paused = false;
        pause_changed = true;
    }
    return 0;
}

void reset_after_load() {
    resume_clock.reset();
    set_fast_forward(false);
    front::reset_touch(); menu.cancel_touch();
    fast_frameskip.reset();
    buttons=0;
    suppress_input=true;
    last_texture=nullptr;
    have_field_edges=false;
#ifdef GPSP_WIDESCREEN
    cinematic={};
    m3wide::reset_after_state();
#endif
}

void update_thumbnail(quick::Slot& ui,const persistence::Slot& slot) {
    ui.occupied=slot.present;
    ui.time=slot.time;
    if (rendered) vita2d_wait_rendering_done();
    if (ui.thumbnail) vita2d_free_texture(ui.thumbnail);
    ui.thumbnail=nullptr;
    if (!slot.time) return;
    ui.thumbnail=vita2d_create_empty_texture_format(60,40,SCE_GXM_TEXTURE_FORMAT_R5G6B5);
    if (!ui.thumbnail) return;
    auto* pixels=static_cast<std::uint8_t*>(vita2d_texture_get_datap(ui.thumbnail));
    const auto stride=vita2d_texture_get_stride(ui.thumbnail);
    for (unsigned y=0;y<40;++y) std::memcpy(pixels+y*stride,slot.picture.data()+y*60,120);
}

void update_slot(unsigned i) { update_thumbnail(menu.slots[i],storage.job.slots[i]); }

bool restore_checkpoint(const std::vector<std::uint8_t>& state) {
    std::vector<std::uint8_t> rollback(retro_serialize_size());
    if (!retro_serialize(rollback.data(),rollback.size()) ||
        !persistence::matching_state_layout(state,rollback)) return false;
    std::array<std::uint8_t,save_size> flash;
    std::memcpy(flash.data(),battery,flash.size());
    const bool ok=retro_unserialize(state.data(),state.size());
    if (!ok && !retro_unserialize(rollback.data(),rollback.size())) retro_reset();
    std::memcpy(battery,flash.data(),flash.size());
    reset_after_load();
    return ok;
}

void complete_storage_job() {
    if (storage.busy.load(std::memory_order_acquire)) return;
    auto& job=storage.job;
    if (storage.job_ready) {
        if (job.automatic) {
            if (job.action==quick::Action::save) {
                resume_clock.completed(job.success);
                menu.auto_save_finished(job.success);
            }
            storage.job_ready=false;
            return;
        }
        if (job.scan) for (unsigned i=0;i<menu.slots.size();++i) update_slot(i);
        if (job.action!=quick::Action::none) {
            if (job.action==quick::Action::load && job.success) {
                job.success=restore_checkpoint(job.state);
                if (job.success) { if(job.quick)menu.open=false;else menu.manual_load_completed(); }
            }
            if (job.success && !job.quick) update_slot(job.slot);
            if (job.quick) menu.notify(job.success?(job.action==quick::Action::save?"@quick_saved":"@quick_loaded"):"@quick_state_failed");
            menu.status=job.success ? "@complete" : "@could_not_complete_the_state_operation";
        }
        if (job.write_settings && !job.settings_saved) {
            menu.status="@could_not_write_settings";
        }
        storage.job_ready=false;
        menu.busy=false;
    }
}

void service_menu_storage(bool scan) {
    if (storage.busy.load(std::memory_order_acquire)) return;
    complete_storage_job();
    auto& job=storage.job;
    const auto action=menu_action;
    if (!scan) menu_action=quick::Action::none;
    if (action==quick::Action::exit) { quit=true; return; }
    if (action==quick::Action::restart) {
        std::array<std::uint8_t,save_size> flash;
        std::memcpy(flash.data(),battery,flash.size());
        retro_reset();
        std::memcpy(battery,flash.data(),flash.size());
        reset_after_load();
        menu.open=false;
        return;
    }
    if (storage.thread<0) {
        if (action!=quick::Action::none) menu.status="@storage_worker_unavailable";
        return;
    }
    const bool save_flash=menu_save_pending && std::memcmp(saved.data(),battery,save_size)!=0;
    menu_save_pending=false;
    if (!scan && action==quick::Action::none && !menu.dirty && !save_flash) return;
    job.scan=scan;
    job.automatic=false;
    job.quick=action==quick::Action::quick_save || action==quick::Action::quick_load;
    job.action=action==quick::Action::quick_save?quick::Action::save:
               action==quick::Action::quick_load?quick::Action::load:action;
    if (action!=quick::Action::none) menu.status=nullptr;
    job.slot=menu.slot;
    job.success=false;
    job.write_settings=menu.dirty;
    job.settings=menu.settings;
    menu.dirty=false;
    if (job.action==quick::Action::save) {
        if (!last_texture || !retro_serialize(job.state.data(),job.state.size())) {
            menu.status="@no_gameplay_frame_available";
            if (job.quick) menu.notify("@quick_save_unavailable");
            menu.dirty|=job.write_settings;
            return;
        }
        if (!job.quick) vita2d_wait_rendering_done();
        const auto* pixels=static_cast<const std::uint8_t*>(vita2d_texture_get_datap(last_texture));
        const auto stride=vita2d_texture_get_stride(last_texture);
        const auto offset=(last_width-width)/2;
        for (unsigned y=0;y<40;++y) for (unsigned x=0;x<60;++x)
            std::memcpy(&job.picture[y*60+x],pixels+y*4*stride+(offset+x*4)*2,2);
    }
    storage.save_pending=save_flash;
    if (save_flash) std::memcpy(storage.snapshot.data(),battery,save_size);
    storage.log[0]=0;
    storage.job_ready=true;
    menu.busy=scan || (action!=quick::Action::none && action!=quick::Action::quick_save);
    storage.submit();
}

bool request_auto_checkpoint() {
    if (!menu.settings.auto_resume || !resume_clock.progress || !last_texture || storage.thread<0 ||
        storage.busy.load(std::memory_order_acquire) || storage.job_ready) return false;
    auto& job=storage.job;
    job.automatic=true;
    job.quick=false;
    job.automatic_enabled=&storage.automatic_enabled;
    job.action=quick::Action::save;
    job.scan=job.write_settings=job.success=false;
    const auto start=sceKernelGetProcessTimeWide();
    menu.auto_save_started();
    const bool ok=retro_serialize(job.state.data(),job.state.size());
    job.serialize_us=sceKernelGetProcessTimeWide()-start;
    resume_clock.attempted();
    if (!ok) { menu.auto_save_finished(false); return false; }
    // GPU only reads these texture pixels; thumbnail copying needs no GPU fence.
    const auto* pixels=static_cast<const std::uint8_t*>(vita2d_texture_get_datap(last_texture));
    const auto stride=vita2d_texture_get_stride(last_texture);
    const auto offset=(last_width-width)/2;
    for (unsigned y=0;y<40;++y) for (unsigned x=0;x<60;++x)
        std::memcpy(&job.picture[y*60+x],pixels+y*4*stride+(offset+x*4)*2,2);
    std::memcpy(job.battery.data(),battery,save_size);
    std::memcpy(storage.snapshot.data(),battery,save_size);
    storage.save_pending=true;
    storage.log[0]=0;
    storage.job_ready=true;
    storage.submit();
    return true;
}

void persist_on_pause_or_exit(bool checkpoint=true) {
    storage.drain();
    complete_storage_job();
    if (checkpoint && request_auto_checkpoint()) {
        storage.drain();
        complete_storage_job();
    }
    flush_save(battery);
    if (menu.dirty) {
        persistence::Job settings;
        settings.write_settings=true;
        settings.settings=menu.settings;
        settings.run();
        if (settings.settings_saved) menu.dirty=false;
        else vita::startup_checkpoint("settings write failed");
    }
}

void startup_resume(bool held_bypass=false) {
    if (!menu.settings.auto_resume || storage.thread<0) return;
    SceCtrlData pad{};
    sceCtrlPeekBufferPositive(0,&pad,1);
    // Fixed physical L bypasses all automatic restoration, including Ask mode.
    if (held_bypass || (pad.buttons&SCE_CTRL_LTRIGGER)) {
        intro_skip_held=true;
        vita::startup_checkpoint("auto-resume bypassed (L held)");
        return;
    }
    auto& job=storage.job;
    job.automatic=true;
    job.quick=false;
    job.action=quick::Action::load;
    job.scan=job.write_settings=false;
    std::memcpy(job.battery.data(),battery,save_size);
    storage.save_pending=false;
    storage.log[0]=0;
    storage.job_ready=true;
    storage.submit(); storage.drain();
    storage.job_ready=false;
    if (!job.success) return;
    bool resume=menu.settings.auto_resume==2;
    if (!resume) {
        update_thumbnail(menu.resume_slot,job.resume);
        audio.close(true);
        media::start_menu_audio();
        menu.show_resume();
        unsigned held=pad.buttons;
        bool release_gate=held!=0;
        while (menu.showing_resume()) {
            sceKernelCheckCallback();
            if (pause_changed) {
                pause_changed=false;
                if (paused) media::suspend_menu_audio();
                else media::start_menu_audio();
                release_gate=true;
            }
            if (paused) { sceKernelDelayThreadCB(10000); continue; }
            const auto now=sceKernelGetProcessTimeWide();
            menu.animate(now);
            sceCtrlPeekBufferPositive(0,&pad,1);
            const auto pressed=release_gate?0:pad.buttons&~held;
            held=pad.buttons;
            if (!held) release_gate=false;
            auto action=menu.input(pressed);
            const auto touch=menu.touch(front::poll_touch(now));
            if (touch!=quick::Action::none) action=touch;
            if (action==quick::Action::resume) resume=true;
            media::update_menu_audio(menu.settings,true,menu.take_sound());
            if (rendered) vita2d_wait_rendering_done();
            present();
            sceKernelDelayThreadCB(16667);
        }
        media::stop_menu_audio();
        audio.open(audio_rate);
        suppress_input=true;
        previous_pad=pad.buttons;
        front::reset_touch();
    }
    if (resume) {
        const bool ok=restore_checkpoint(job.state);
        vita::startup_checkpoint(ok?"auto-resume restored (battery preserved)":"auto-resume restore failed; normal boot");
    }
}

bool confirm_hq_audio(bool& resume_bypass) {
    if(!roms::active->hq)return true;
    if(!menu.show_hq_warning()){
        vita::startup_checkpoint("HQ warning unavailable; exiting before guest execution");return false;
    }
    audio.close(true);media::start_menu_audio();front::reset_touch();
    quick::Action choice=quick::Action::none;
    SceCtrlData pad{};
    while(menu.showing_hq_warning()){
        sceKernelCheckCallback();
        if(pause_changed){
            pause_changed=false;
            if(paused)media::suspend_menu_audio();else media::start_menu_audio();
            menu.reset_hq_warning_input();front::reset_touch();
        }
        if(paused){sceKernelDelayThreadCB(10000);continue;}
        const auto now=sceKernelGetProcessTimeWide();menu.animate(now);
        sceCtrlPeekBufferPositive(0,&pad,1);
        // Remember launch-time L even though confirmation requires its release.
        if(choice==quick::Action::none && (pad.buttons&SCE_CTRL_LTRIGGER))resume_bypass=true;
        const auto action=menu.hq_warning_input(pad.buttons,front::poll_touch(now));
        if(action!=quick::Action::none)choice=action;
        media::update_menu_audio(menu.settings,true,menu.take_sound());
        if(rendered)vita2d_wait_rendering_done();
        present();sceKernelDelayThreadCB(16667);
    }
    media::stop_menu_audio();front::reset_touch();
    suppress_input=true;previous_pad=pad.buttons;
    if(choice!=quick::Action::resume)return false;
    const bool ready=audio.open(audio_rate);apply_settings();return ready;
}

bool play() {
    front::start_touch();
    storage.start();
    diagnostic_events.add("build=v2.2.1-hq-warning bounded_diagnostics=1 storage_thread=%08x\n",unsigned(storage.thread));
    storage.job.state.resize(retro_serialize_size());
    bool slots_scanned=false;
    if (!menu.init()) vita::startup_checkpoint("quick menu font unavailable");
    apply_settings();
    if (storage.thread < 0) vita::startup_checkpoint("storage worker unavailable");
    const auto callback = sceKernelCreateCallback("gpSP power", 0, power_event, nullptr);
    const int power_slot = callback < 0 ? callback : scePowerRegisterCallback(callback);
    if (power_slot < 0) std::fprintf(stderr, "power callback registration failed: %08x\n", unsigned(power_slot));
    if(menu.show_language_choice()){
        audio.close(true);media::start_menu_audio();front::reset_touch();
        SceCtrlData pad{};sceCtrlPeekBufferPositive(0,&pad,1);
        unsigned held=pad.buttons;bool release_gate=held!=0;
        bool choice_submitted=false;
        while(menu.showing_language_choice()){
            sceKernelCheckCallback();
            if(pause_changed){pause_changed=false;if(paused)media::suspend_menu_audio();else media::start_menu_audio();release_gate=true;front::reset_touch();}
            if(paused){sceKernelDelayThreadCB(10000);continue;}
            const auto now=sceKernelGetProcessTimeWide();menu.animate(now);
            sceCtrlPeekBufferPositive(0,&pad,1);
            const auto pressed=release_gate?0:pad.buttons&~held;held=pad.buttons;if(!held)release_gate=false;
            menu.input(pressed);menu.touch(front::poll_touch(now));
            if(!choice_submitted && !menu.settings.needs_language_choice(unsigned(roms::active->language))){
                auto& job=storage.job;job.write_settings=true;job.settings=menu.settings;
                if(storage.thread>=0){storage.job_ready=true;storage.submit();}else job.run();
                choice_submitted=true;
            }
            media::update_menu_audio(menu.settings,true,menu.take_sound());
            if(rendered)vita2d_wait_rendering_done();
            present();sceKernelDelayThreadCB(16667);
        }
        // No guest execution has started. Persist on the worker before proceeding.
        auto& job=storage.job;
        if(storage.thread>=0){storage.drain();storage.job_ready=false;}
        if(job.settings_saved)menu.dirty=false;else vita::startup_checkpoint("language choice persistence failed");
        job.write_settings=false;
        media::stop_menu_audio();audio.open(audio_rate);apply_settings();
        suppress_input=true;previous_pad=pad.buttons;front::reset_touch();
    }
    bool resume_bypass=false;
    if(!confirm_hq_audio(resume_bypass)){
        // No CPU frame or checkpoint has run: do not save or serialize on exit.
        front::stop_touch();storage.stop();
        if(rendered)vita2d_wait_rendering_done();
        menu.shutdown();
        if(power_slot>=0)scePowerUnregisterCallback(callback);
        if(callback>=0)sceKernelDeleteCallback(callback);
        return false;
    }
    startup_resume(resume_bypass);
    if(!paused)gpu_boost.resume();
    gpu_ui_ready=true;
    sync_gpu_boost();
    front::SpeedClock schedule;
    schedule.reset(sceKernelGetProcessTimeWide(),1);
    auto& deadline=schedule.deadline;
    auto log_start = deadline;
    std::uint64_t next_diagnostic_events=0;
    auto save_time = deadline;
    auto batch_start = translated_frames;
    unsigned frames = 0;
#ifdef GPSP_WIDESCREEN
    std::uint64_t display_draw_us=0, display_wait_us=0;
    unsigned display_samples=0;
    const auto display_key=[] {
        return unsigned(menu.settings.shader)*256+unsigned(menu.settings.gba_color)*128+
               menu.settings.shader_intensity+1024*unsigned(std::max(0,gpu_boost.actual()));
    };
    unsigned display_sample_key=display_key();
#endif
    auto& fractional=schedule.fraction;
    std::uint64_t present_start_count=guest_presented,skipped_start_count=skipped_presentations;
    std::uint64_t rendered_start_count=core_rendered,core_skip_start_count=core_skipped;
    struct SubsystemCosts {
        std::uint64_t cpu=0,native=0,wide=0,mix=0,resample=0,draw=0,present=0,wait=0,upload=0;
        unsigned samples=0,render_samples=0,frames=0;
    } timings;
    while (!quit) {
        sceKernelCheckCallback();
        SceAppMgrSystemEvent event{};
        if (sceAppMgrReceiveSystemEvent(&event) >= 0 && event.systemEvent == SCE_APPMGR_SYSTEMEVENT_ON_RESUME) {
            paused = false;
            pause_changed = true;
        }
        if (pause_changed) {
            set_fast_forward(false);
            front::reset_touch(); menu.cancel_touch();
            fast_frameskip.reset();
            pause_changed = false;
            if(paused)gpu_boost.suspend();else gpu_boost.resume();
            persist_on_pause_or_exit(paused);
            if (paused) {
                if (menu_audio) media::suspend_menu_audio();
                else audio.pause();
            } else if (menu_audio) media::start_menu_audio();
            else if (!speed_changed) {
                audio.close();
                audio.open(audio_rate);
            }
            deadline = log_start = save_time = sceKernelGetProcessTimeWide();
            resume_clock.sample(deadline,false,menu.settings.auto_resume!=0);
            batch_start = translated_frames;
            frames = 0;
            fractional = 0;
            last_audio_production = 0;
            vita::startup_checkpoint(paused ? "suspended" : "resumed");
        }
        if (paused) { sceKernelDelayThreadCB(10000); continue; }
        const auto ui_start=sceKernelGetProcessTimeWide();
        poll_input();
        sync_gpu_boost();
        resume_clock.sample(ui_start,!menu.open && menu.position<=0 && !menu_audio,menu.settings.auto_resume!=0);
        if (menu.open!=previous_menu_open) {
            previous_menu_open=menu.open;
            set_fast_forward(false);
            front::reset_touch(); menu.cancel_touch();
            fast_frameskip.reset();
        }
        if (speed_changed) {
            speed_changed=false;
            fast_audio_live=fast_audio_failed=false;
            apply_settings();
            if (!menu_audio && !menu.open && menu.position<=0) {
                audio.close(true);
                if (!fast_forward || menu.settings.fast_audio) {
                    const bool opened=audio.open(audio_rate);
                    fast_audio_live=fast_forward && opened;
                    fast_audio_failed=fast_forward && !opened;
                    if (fast_audio_live) audio.set_accelerated(menu.settings.fast_speed);
                }
            }
            schedule.reset(sceKernelGetProcessTimeWide(),fast_forward?menu.settings.fast_speed:1);
            achieved_speed.reset(schedule.deadline,schedule.speed);
            presentation_clock.reset();
            fast_frameskip.reset();
            log_start=deadline; frames=0;
            present_start_count=guest_presented; skipped_start_count=skipped_presentations;
            rendered_start_count=core_rendered; core_skip_start_count=core_skipped; timings={};
            last_audio_production=0;
        }
        diagnostic_events.context(menu.settings.diagnostics,menu.open || menu.position>0 || menu_audio);
        menu.animate(ui_start);
        menu.speed_indicator(fast_forward);
        if (menu.open || menu.position>0 || menu_audio) {
            if (!menu_audio) {
                audio.close(true);
                media::start_menu_audio();
                menu_audio=true;
                menu_save_pending=true;
            }
            media::update_menu_audio(menu.settings,menu.open,menu.take_sound());
        }
        if (menu.open || menu.position>0 || (menu_audio && media::menu_fading())) {
            const bool scan=!slots_scanned && menu_action==quick::Action::none && storage.thread>=0 &&
                !storage.busy.load(std::memory_order_acquire);
            service_menu_storage(scan);
            slots_scanned|=scan;
            if (rendered) vita2d_wait_rendering_done();
            present();
            const auto spent=sceKernelGetProcessTimeWide()-ui_start;
            if (ui_start>=next_pool_log && storage.thread>=0 && !storage.busy.load(std::memory_order_acquire) && !storage.job_ready) {
                diagnostic::Buffer output(storage.log.data(),storage.log.size());
                diagnostic_events.flush(output);
                char pool[256];draw_pool.log(pool,sizeof pool);output.append(pool);output.finish();
                storage.save_pending=false;
                storage.submit();
                next_pool_log=ui_start+2000000;
            }
            if (spent<16667) sceKernelDelayThreadCB(16667-spent);
            continue;
        }
        service_menu_storage(false);
        if (menu_audio) {
            media::stop_menu_audio();
            audio.open(audio_rate);
            menu_audio=false;
            diagnostic_events.context(menu.settings.diagnostics,false);
            suppress_input=true;
            buttons=0;
            deadline=log_start=sceKernelGetProcessTimeWide();
            frames=fractional=0;
            batch_start=translated_frames;
            last_audio_production=0;
            schedule.reset(deadline,1);
            fast_frameskip.reset();
            present_start_count=guest_presented; skipped_start_count=skipped_presentations;
            rendered_start_count=core_rendered; core_skip_start_count=core_skipped; timings={};
        }


#ifdef GPSP_WIDESCREEN
        m3wide::gpsp_wide_enabled = wide_texture && cinematic.prepare_margins();
        m3wide::set_sky_reveal(wide_texture ? 1.f - cinematic.width() / float(m3wide::margin) : 0.f);
        m3wide::gpsp_wide_allow_actors = m3wide::gpsp_wide_enabled;
        m3wide::gpsp_wide_scanlines = m3wide::gpsp_wide_render_us = 0;
        m3wide::gpsp_wide_measure = (wide_frame_clock++ % 30) == 0;
#endif
        audio_this_frame = false;
        cost = {};
        const auto frame_start = sceKernelGetProcessTimeWide();
#ifdef GPSP_WIDESCREEN
        render_guest_frame=fast_frameskip.render(frame_start,fast_forward,menu.settings.fast_frameskip);
        gpsp_frontend_skip_frame(render_guest_frame?0:1);
#endif
        retro_run();
        const auto audio_start = sceKernelGetProcessTimeWide();
        if (fast_forward) {
            achieved_speed.frame(audio_start,schedule.speed);
            if (fast_audio_live) {
                audio.set_accelerated(achieved_speed.ratio);
                audio.end_frame();
                if (audio.accelerated_unstable()) {
                    audio.close(true);
                    fast_audio_live=false; fast_audio_failed=true;
                }
            }
        } else audio.end_frame();
        const auto end = sceKernelGetProcessTimeWide();
        cost.audio = end - audio_start;
        cost.total = end - frame_start;
        resume_clock.frame(cost.total,previous_wake_late);
        if (fast_forward) fast_frameskip.observe(end,render_guest_frame,cost.total,schedule.speed);
        cost.cpu = (audio_start - frame_start) - cost.wait - cost.upload - cost.draw - cost.present;
#ifdef GPSP_WIDESCREEN
        ++timings.frames;
        timings.draw+=cost.draw; timings.present+=cost.present;
        timings.wait+=cost.wait; timings.upload+=cost.upload;
        if (m3wide::gpsp_wide_measure) {
            const unsigned ppu=gpsp_frontend_native_us+m3wide::gpsp_wide_render_us;
            timings.cpu+=cost.cpu>ppu+gpsp_frontend_audio_us?cost.cpu-ppu-gpsp_frontend_audio_us:0;
            timings.native+=gpsp_frontend_native_us;
            timings.wide+=m3wide::gpsp_wide_render_us;
            timings.mix+=gpsp_frontend_audio_us>cost.resample?gpsp_frontend_audio_us-cost.resample:0;
            timings.resample+=cost.resample;
            ++timings.samples;
            timings.render_samples+=render_guest_frame;
        }
        if (const unsigned key=display_key();key!=display_sample_key) {
            display_sample_key=key;
            display_draw_us=display_wait_us=display_samples=0;
        }
        if (cost.draw) {
            display_draw_us+=cost.draw;
            display_wait_us+=cost.wait;
            ++display_samples;
        }
#endif
        cost.wake_late = previous_wake_late;
        if (cost.total + cost.wake_late > longest.total + longest.wake_late) longest = cost;
        ++frames;
        const auto now = sceKernelGetProcessTimeWide();
        if (!fast_forward && resume_clock.due()) request_auto_checkpoint();
        if (storage.thread >= 0 && !storage.busy.load(std::memory_order_acquire) && !storage.job_ready) {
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
                current_fps=frames*1000000.0/(now-log_start);
                if (!menu.settings.diagnostics) { frames=0; log_start=now; batch_start=translated_frames; longest={}; }
                else {
                    diagnostic::Buffer buffer(storage.log.data(),storage.log.size());
                    auto* output=&buffer;
                    diagnostic_events.flush(buffer);
                    output->print( "fps=%.3f arm_dynarec=%s translated_frames=%llu\n",
                        frames * 1000000.0 / (now - log_start), translated_frames > batch_start ? "active" : "inactive",
                        static_cast<unsigned long long>(translated_frames - batch_start));
                    const double seconds=(now-log_start)/1000000.0;
                    output->print("guest_fps=%.3f presented_fps=%.3f actual_speed=%.3f target_speed=%u skipped_presentations=%llu touch_left=%u touch_right=%u speed_transitions=%u\n",
                        frames/seconds,(guest_presented-present_start_count)/seconds,
                        frames/seconds/59.727501,schedule.speed,
                        static_cast<unsigned long long>(skipped_presentations-skipped_start_count),
                        touch_left_gestures,touch_right_gestures,speed_changes);
                    output->print("fast_audio requested=%s active=%u muted_fallback=%u volume_percent=%u measured_speed=%.3f\n",
                        menu.settings.fast_audio?"accelerated":"muted",unsigned(fast_audio_live),
                        unsigned(fast_audio_failed),unsigned(menu.settings.fast_volume),achieved_speed.ratio);
                    output->print("frameskip mode=%u display_target=%u requested_speed=%u actual_speed=%.3f rendered_fps=%.3f core_skipped=%llu\n",
                        unsigned(menu.settings.fast_frameskip),fast_frameskip.display_hz(),schedule.speed,
                        frames/seconds/59.727501,(core_rendered-rendered_start_count)/seconds,
                        static_cast<unsigned long long>(core_skipped-core_skip_start_count));
                    const auto sampled=std::max(1u,timings.samples),rendered_samples=std::max(1u,timings.render_samples);
                    const auto timed_frames=std::max(1u,timings.frames);
                    output->print("subsystems samples=%u rendered_samples=%u cpu_device_us=%u native_ppu_us=%u wide_ppu_us=%u audio_mix_us=%u resample_us=%u upload_us=%u shader_draw_us=%u presentation_us=%u gpu_wait_us=%u\n",
                        timings.samples,timings.render_samples,unsigned(timings.cpu/sampled),
                        unsigned(timings.native/rendered_samples),unsigned(timings.wide/rendered_samples),
                        unsigned(timings.mix/sampled),unsigned(timings.resample/sampled),
                        unsigned(timings.upload/timed_frames),unsigned(timings.draw/timed_frames),
                        unsigned(timings.present/timed_frames),unsigned(timings.wait/timed_frames));
                    audio.log(output);
#ifdef GPSP_WIDESCREEN
                    gpu_boost.sample();
                    output->print("display shader=%u gba_color=%u intensity=%u samples=%u draw_avg_us=%u gpu_wait_avg_us=%u gpu_policy=%u gpu_recommended_mhz=%d gpu_requested_mhz=%d gpu_actual_mhz=%d gpu_owned=%u gpu_result=%08x\n",
                                 unsigned(menu.settings.shader),unsigned(menu.settings.gba_color),
                                 unsigned(menu.settings.shader_intensity),display_samples,
                                 unsigned(display_draw_us/std::max(1u,display_samples)),
                                 unsigned(display_wait_us/std::max(1u,display_samples)),unsigned(menu.settings.gpu_boost),
                                 gpu_boost.recommendation(),gpu_boost.requested(),gpu_boost.actual(),
                                 unsigned(gpu_boost.owned()),unsigned(gpu_boost.result()));
                    display_draw_us=display_wait_us=display_samples=0;
#endif
                    output->print( "pacing audio_max_gap_us=%llu late_frames=%llu rebases=%llu\n",
                                 static_cast<unsigned long long>(worst_production_gap),
                                 static_cast<unsigned long long>(late_frames), static_cast<unsigned long long>(pacing_rebases));
                    worst_production_gap = late_frames = pacing_rebases = 0;
#ifdef GPSP_WIDESCREEN
                    output->print( "display_mode=%s ", m3wide::mode_name(display_mode));
                    output->print( "border_px=%.1f measured_ppu_frames=%u ", cinematic.width(), measured_frames);
                    const auto debug=m3wide::render_debug();
                    output->print("wide_state eligible=%u border_px=%.2f scene=%s map=%04x margins_valid=%u layers=%x sunflower=%u\n",
                        unsigned(debug.eligible),cinematic.width(),debug.scene,debug.map,unsigned(debug.margins_valid),debug.layers,unsigned(debug.sunflower));
                    output->print("border_policy target=%s reason=%s uses_field=%u mixed=%u camera_snap=%u epochs=%u/%u pending_empty=%x\n",
                        cinematic.closing()?"native":"wide",cinematic.reason(),unsigned(debug.uses_field),unsigned(debug.mixed_frame),
                        unsigned(debug.camera_snap),debug.frame_epoch,debug.room_epoch,debug.empty_pending);
                    m3wide::log_forced(output, extended_frames, extra_ppu_us, widescreen_us);
                    extended_frames = extra_ppu_us = widescreen_us = measured_frames = 0;
                    m3wide::log_actors(output);
#endif
                    output->print( "slowest_frame_us=%u cpu=%u gpu_wait=%u upload=%u draw=%u present=%u audio_end=%u vm_sync=%u vm_sync_calls=%u wake_late=%u\n",
                                 longest.total, longest.cpu, longest.wait, longest.upload, longest.draw,
                                 longest.present, longest.audio, longest.cache, longest.cache_calls, longest.wake_late);
                    output->print( "storage last_save_us=%u last_log_us=%u main_service_max_us=%u\n",
                                 storage.save_us.load(std::memory_order_relaxed),
                                 storage.log_us.load(std::memory_order_relaxed), longest_service_us);
                    output->print("diagnostic_worker batches=%u errors=%u\n",storage.log_batches.load(std::memory_order_relaxed),storage.log_errors.load(std::memory_order_relaxed));
                    char pool_info[256]; draw_pool.log(pool_info,sizeof pool_info); output->append(pool_info);
                    output->finish();
                    longest_service_us = 0;
                    longest = {};
                    log_start = now;
                    batch_start = translated_frames;
                    frames = 0;
                    present_start_count=guest_presented; skipped_start_count=skipped_presentations;
                    rendered_start_count=core_rendered; core_skip_start_count=core_skipped; timings={};
                }
            }
            if (!storage.log[0] && diagnostic_events.pending() && now>=next_diagnostic_events) {
                next_diagnostic_events=now+250000;
                diagnostic::Buffer output(storage.log.data(),storage.log.size());
                diagnostic_events.flush(output);output.finish();
            }
            if (storage.log[0] || storage.save_pending) storage.submit();
        }
        schedule.advance();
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
            const auto frame_us = frame_ticks * 1000000 / (clock_hz*schedule.speed);
            if (after - deadline > 2 * frame_us) {
                deadline = after - frame_us;
                ++pacing_rebases;
            }
        }
    }
    gpu_boost.shutdown();
    if (menu_audio) media::stop_menu_audio();
    front::stop_touch();
    persist_on_pause_or_exit();
    // Persist the final verified restoration through the existing log worker.
    if(storage.thread>=0&&diagnostic_events.pending()) {
        diagnostic::Buffer output(storage.log.data(),storage.log.size());
        diagnostic_events.flush(output);output.finish();
        storage.save_pending=false;storage.submit();
    }
    storage.stop();
    if (rendered) vita2d_wait_rendering_done();
    for (auto& slot : menu.slots) if (slot.thumbnail) vita2d_free_texture(slot.thumbnail);
    if (menu.resume_slot.thumbnail) vita2d_free_texture(menu.resume_slot.thumbnail);
    menu.shutdown();
    if (power_slot >= 0) scePowerUnregisterCallback(callback);
    if (callback >= 0) sceKernelDeleteCallback(callback);
    return true;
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
    std::fprintf(stderr,"build=v2.2.1-rom-detection-check manifest=16\n");
    roms::Fingerprint fingerprint;
    roms::active=roms::identify(rom,fingerprint);
    const bool bios_ok=validate(bios,16384,persistence::bios_crc);
    std::fprintf(stderr,"ROM id=%s size=%u crc=%08x sha256=%s header=%u profile=%u\n",roms::active?roms::active->id:"unsupported",unsigned(fingerprint.size),fingerprint.crc,fingerprint.sha256,unsigned(fingerprint.valid_header),roms::active?roms::active->profile:0);
    std::fprintf(stderr,"ROM validation=%s\n",roms::failure_name(fingerprint.failure));
    graphics_ready = vita2d_init_advanced(1024 * 1024) == 1;
    if (!graphics_ready) {
        vita::startup_checkpoint("startup failed: GXM");
        return 1;
    }
    draw_pool.capacity=draw_pool.remaining=vita2d_pool_free_space();
    std::fprintf(stderr,"drawing pool allocated=%u requested=%u\n",draw_pool.capacity,1024u*1024);
    vita2d_set_clear_color(0xff000000u);
    vita2d_set_vblank_wait(0);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    persistence::load_settings(menu.settings,&menu.dirty);
    l10n::select(menu.settings.interface_language(roms::active?unsigned(roms::active->language):0),roms::active?roms::active->language:roms::Language::en);
    if(!roms::active||!bios_ok){
        std::fprintf(stderr,"startup blocked: rom_supported=%u bios_valid=%u rom_validation=%s\n",unsigned(roms::active!=nullptr),unsigned(bios_ok),roms::failure_name(fingerprint.failure));
        if(menu.init()){
            SceCtrlData pad{};bool released=false;
            do{
                vita2d_start_drawing();vita2d_clear_screen();
                menu.draw_startup_error(!bios_ok,fingerprint.crc,unsigned(fingerprint.size));
                vita2d_end_drawing();vita2d_swap_buffers();
                sceCtrlPeekBufferPositive(0,&pad,1);if(!pad.buttons)released=true;
                sceKernelDelayThreadCB(16667);
            }while(!released||!(pad.buttons&(SCE_CTRL_CROSS|SCE_CTRL_CIRCLE)));
            vita2d_wait_rendering_done();menu.shutdown();
        }
        vita2d_fini();return 1;
    }
    std::snprintf(directory,sizeof directory,"%s",roms::progress_root(*roms::active));
    std::snprintf(save,sizeof save,"%s/mother3-gpsp.sav",directory);
    std::snprintf(previous_save,sizeof previous_save,"%s/mother3-gpsp.sav.bak",directory);
    std::snprintf(pending_save,sizeof pending_save,"%s/mother3-gpsp.sav.tmp",directory);
    sceIoMkdir("ux0:data/mother3/variants",0777);sceIoMkdir(directory,0777);
    persistence::select_rom(roms::active->crc,directory);
    storage.job=persistence::Job{};
#ifdef GPSP_WIDESCREEN
    m3wide::select_profile(roms::active->profile);
#endif
    // Finish firmware playback and close its decoder before gpSP opens the VM domain.
    intro_skip_held=menu.settings.startup_intro && media::play_intro();
#ifdef GPSP_WIDESCREEN
    m3_display_init();
#endif

    retro_set_environment(environment);
    retro_set_video_refresh(video);
    retro_set_audio_sample(audio_sample);
    retro_set_audio_sample_batch(audio_batch);
    retro_set_input_poll([] {});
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
                !(roms::active->crc==0xe73b0f7du && (load_save("ux0:data/mother3/mother3.srm") || load_save("ux0:data/mother3/mother3.sav"))))
                std::memcpy(saved.data(), battery, save_size);
            texture = vita2d_create_empty_texture_format(width, height, SCE_GXM_TEXTURE_FORMAT_R5G6B5);
            if (texture) {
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
                if (audio.open(audio_rate)) {
                    std::fprintf(stderr, "gpSP ARM dynarec enabled; core_fps=%.6f source_audio_hz=%u\n",
                                 info.timing.fps, audio_rate);
                    if(play())flush_save(battery);
                    result = 0;
                }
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
        m3_display_fini();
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
