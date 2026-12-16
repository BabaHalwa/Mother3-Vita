# The worker receives immutable snapshots and has no access to presentation
# callbacks, motion tags, host APIs or the live GBA device state.
set(raster_begin "void render_scanline_internal(")
set(raster_end "void render_scanline_wide(")
string(FIND "${ppu_text}" "${raster_begin}" raster_first)
string(FIND "${ppu_text}" "${raster_end}" raster_last)
if(raster_first LESS 0 OR raster_last LESS raster_first)
    message(FATAL_ERROR "Missing pinned software scanline renderer.")
endif()
math(EXPR raster_length "${raster_last} - ${raster_first}")
string(SUBSTRING "${ppu_text}" ${raster_first} ${raster_length} raster_original)
set(raster "${raster_original}")
string(REPLACE "${raster_begin}" "template<bool Immutable = false>\n${raster_begin}" raster "${raster}")
string(REPLACE "fill_tags(kScreenWidth);" "if constexpr (!Immutable) fill_tags(kScreenWidth);" raster "${raster}")
string(REPLACE "if (g_tag_row)" "if (!Immutable && g_tag_row)" raster "${raster}")
foreach(hook IN ITEMS obj_focus background screen_overlay)
    string(REPLACE "foreign_presentation_internal::${hook}()"
        "(Immutable ? nullptr : foreign_presentation_internal::${hook}())" raster "${raster}")
endforeach()
string(REPLACE "if (apply_foreign_obj_focus(" "if (!Immutable && apply_foreign_obj_focus(" raster "${raster}")
string(REPLACE "const ForeignObjFocusResult focus_result ="
    "const ForeignObjFocusResult focus_result = Immutable ? ForeignObjFocusResult{} :" raster "${raster}")
string(REPLACE "${raster_original}" "${raster}" ppu_text "${ppu_text}")

string(REPLACE "if (!rasterization_enabled_) return;\n    const bool record"
    [=[if (!rasterization_enabled_) return;
    if (y == 0) vita::raster_worker::begin_frame();
    if (!view_expanded() && !high_resolution_ && !presentation_ && !g_ppu_record_motion &&
        !foreign_presentation_internal::background() && !foreign_presentation_internal::screen_overlay() &&
        !foreign_presentation_internal::obj_focus()) {
        const auto render = [](uint8_t* dest, unsigned row, uint16_t display,
                               const uint8_t* regs, vita::gpu_ppu::RasterMemory memory) {
            render_scanline_internal<true>(dest, row, display, regs, memory.vram,
                memory.oam, memory.palette, kScreenWidth, kScreenHeight);
        };
        const vita::gpu_ppu::RasterMemory live{vram, oam, pal};
        const auto decision = vita::gpu_ppu::record(y, dispcnt, affine_io.data(), live);
        if (decision == vita::gpu_ppu::Line::deferred) return;
        if (decision == vita::gpu_ppu::Line::replay) {
            const auto saved = vita::gpu_ppu::replay_memory();
            for (unsigned row = 0; row < vita::gpu_ppu::replay_count(); ++row) {
                const auto* regs = vita::gpu_ppu::replay_io(row);
                const auto display = load_u16_le(regs);
                if (!vita::raster_worker::submit(render, work_fb_.data(), row, display, regs, saved, 1))
                    render(work_fb_.data(), row, display, regs, saved);
            }
            if (vita::gpu_ppu::replay_count() > y) return;
        }
        if (vita::raster_worker::submit(render, work_fb_.data(), y, dispcnt, affine_io.data(), live,
                                        std::uint64_t(vita::gpu_ppu::video_write_epoch) << 1))
            return;
    }
    const bool record]=] ppu_text "${ppu_text}")

foreach(entry IN ITEMS "void GbaPpu::mark_framebuffer_latched() {" "void GbaPpu::reset() {"
                       "void GbaPpu::deserialize(gbarecomp::debug::SnapshotReader& r) {"
                       "uint32_t top, uint32_t bottom) {"
                       "void GbaPpu::set_rasterization_enabled(bool enabled) {")
    string(REPLACE "${entry}" "${entry}\n    vita::raster_worker::finish();" ppu_text "${ppu_text}")
endforeach()
