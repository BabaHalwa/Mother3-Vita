# SPDX-License-Identifier: GPL-2.0-only
"""Add a side-strip pass to the pinned gpSP video renderer."""
from pathlib import Path
import sys

root = Path(sys.argv[1])
path = root / 'video.cc'
source = path.read_text()


def edit(old, new, count=1):
    global source
    if source.count(old) != count:
        raise ValueError(f'gpSP video anchor changed: {old[:60]}')
    source = source.replace(old, new)


edit('static u8 obj_priority_list[5][160][128];\nstatic u8 obj_priority_count[5][160];\nstatic u8 obj_alpha_count[160];', '''struct WideObjectLists {
  u8 list[5][160][128];
  u8 count[5][160];
  u8 alpha[160];
};
static WideObjectLists native_objects, margin_objects;
static WideObjectLists *object_lists = &native_objects;
#define obj_priority_list (object_lists->list)
#define obj_priority_count (object_lists->count)
#define obj_alpha_count (object_lists->alpha)
static bool margin_objects_dirty = true;''')

# The core's native renderer uses zero bias. The presentation pass renders
# in local coordinates 0..21 with a signed horizontal projection.
index = source.index('static void render_scanline_conditional(')
source = source[:index] + '''extern "C" {
extern int gpsp_wide_enabled;
extern unsigned short gpsp_wide_pixels[160 * 44];
extern unsigned gpsp_wide_scanlines, gpsp_wide_render_us;
void gpsp_wide_begin(void);
unsigned gpsp_wide_clock(void);
void gpsp_wide_text(unsigned bg, int x, unsigned y, unsigned count, unsigned char *pixels);
}
static int wide_bias;
static bool wide_pass;

''' + source[index:]

index = source.index('template<typename stype, rendtype rdtype, bool isbase>\nstatic void render_scanline_text(')
source = source[:index] + '''template<typename dtype, rendtype rdtype, bool isbase>
static inline void rend_pix_8bpp(dtype *, u8, u32, u32, const u16 *);

''' + source[index:]
edit('  // Tile mode has 4 and 8 bpp modes.', '''  if (wide_pass) {
    u8 indices[22];
    gpsp_wide_text(layer, wide_bias + (int)start, read_ioreg(REG_VCOUNT), end - start, indices);
    stype *dest = (stype *)scanline + start;
    for (u32 i = 0; i < end - start; ++i)
      rend_pix_8bpp<stype, rdtype, isbase>(dest + i, indices[i], color_flags(5), color_flags(layer), paltbl);
    return;
  }
  // Tile mode has 4 and 8 bpp modes.''')
edit('(start * dx)', '((s32(start) + wide_bias) * dx)', 2)
edit('(start * dy)', '((s32(start) + wide_bias) * dy)', 2)
edit('.obj_x = (s32)((u32)obj_attr1 << 23) >> 23,', '''.obj_x = (wide_pass && (obj_attr1 & 511) < 262
                ? (s32)(obj_attr1 & 511) : (s32)((u32)obj_attr1 << 23) >> 23) - wide_bias,''')
edit('static void order_obj(u32 video_mode)', 'static void order_obj(u32 video_mode, bool margins = false)')
edit('      if(((obj_x + obj_width) > 0) && (obj_x < 240))', '''      if (margins && (obj_attr1 & 511) < 262) obj_x = obj_attr1 & 511;
      const bool visible = margins ? ((obj_x < 0 && obj_x + obj_width > -22) ||
                                      (obj_x < 262 && obj_x + obj_width > 240))
                                   : (obj_x + obj_width > 0 && obj_x < 240);
      if (visible)''')

edit('void update_scanline(void)\n{', '''// Each side uses the original layer, OBJ, brightness and alpha kernels.
// Rectangular windows that meet a native edge continue into that margin.
static int wide_window_mask(int x, u32 y, u32 dispcnt)
{
  if (!(dispcnt & 0xe000)) return 0x3f;
  for (unsigned win = 0; win < 2; ++win) {
    if (!(dispcnt & (0x2000u << win))) continue;
    const u32 v = read_ioreg(REG_WINxV(win));
    const u32 h = read_ioreg(REG_WINxH(win));
    const int left = h >> 8, right = h & 255;
    if (left == right || !in_window_y(y, v >> 8, v & 255)) continue;
    const bool inside = left < right ? ((x >= left || left == 0) && (x < right || right >= 240))
                                    : (x >= left || x < right);
    if (inside) return (read_ioreg(REG_WININ) >> (8 * win)) & 0x3f;
  }
  return dispcnt & 0x8000 ? -1 : read_ioreg(REG_WINOUT) & 0x3f;
}

static void render_wide_margins(u32 y, u32 mode, u32 dispcnt)
{
  if (y == 0) {
    gpsp_wide_scanlines = gpsp_wide_render_us = 0;
    gpsp_wide_begin();
    margin_objects_dirty = true;
  }
  if (gpsp_wide_scanlines == y) ++gpsp_wide_scanlines;
  u16 *out = gpsp_wide_pixels + y * 44;
  if (dispcnt & 0x80) { memset(out, 0xff, 44 * sizeof(u16)); return; }
  const bool sample_time = (y & 7) == 0;
  const unsigned began = sample_time ? gpsp_wide_clock() : 0;
  object_lists = &margin_objects;
  if (margin_objects_dirty) { order_obj(mode, true); margin_objects_dirty = false; }
  order_layers((dispcnt >> 8) & active_layers[mode], y);
  wide_pass = true;
  for (unsigned side = 0; side < 2; ++side) {
    wide_bias = side ? 240 : -22;
    u16 scratch[2 * GBA_SCREEN_PITCH];
    for (unsigned first = 0, last; first < 22; first = last) {
      const int mask = wide_window_mask(wide_bias + int(first), y, dispcnt);
      for (last = first + 1; last < 22 && wide_window_mask(wide_bias + int(last), y, dispcnt) == mask; ++last) {}
      if (mask < 0) render_windowobj_pass(scratch, first, last);
      else render_scanline_conditional(first, last, scratch, mask);
    }
    memcpy(out + side * 22, scratch, 22 * sizeof(u16));
  }
  wide_pass = false;
  wide_bias = 0;
  object_lists = &native_objects;
  if (sample_time) gpsp_wide_render_us += 8 * (gpsp_wide_clock() - began);
}

void update_scanline(void)
{''')
edit('    order_obj(video_mode);\n    reg[OAM_UPDATED] = 0;', '    order_obj(video_mode);\n    margin_objects_dirty = true;\n    reg[OAM_UPDATED] = 0;')
edit('    render_scanline_window(screen_offset);', '''    render_scanline_window(screen_offset);

  if (gpsp_wide_enabled && vcount < 160) render_wide_margins(vcount, video_mode, dispcnt);''')
path.write_text(source)

# Call the frontend only at the confirmed visibility calls and their returns.
# gpSP still executes the original Thumb calls and charges their normal cycles.
path = root / 'cpu_threaded.c'
source = path.read_text()
position = source.index('bool translate_block_thumb(u32 pc, bool ram_region)\n{')
before = source[:position]
source = source[position:]
edit('    thumb_base_cycles();', '''    thumb_base_cycles();

#if defined(VITA) && defined(ARM_ARCH)
    switch (pc) {
    case 0x08030bd2: case 0x08030bd6: case 0x08030be4: case 0x08030be8:
      generate_update_pc(pc);
      generate_function_far_call(armfn_m3wide_actor);
      break;
    }
#endif''')
path.write_text(before + source)

path = root / 'arm/arm_emit.h'
source = path.read_text()
edit('void thumb_cheat_hook(void);', 'void thumb_cheat_hook(void);\nvoid m3wide_actor_hook(void);')
edit('#define armfn_block_user          15', '#define armfn_block_user          15\n#define armfn_m3wide_actor        16')
edit('  reg[REG_USERDEF + armfn_debug_trace] = (u32)trace_instruction;', '''  reg[REG_USERDEF + armfn_debug_trace] = (u32)trace_instruction;
  reg[REG_USERDEF + armfn_m3wide_actor] = (u32)m3wide_actor_hook;''')
path.write_text(source)

path = root / 'arm/arm_stub.S'
source = path.read_text()
edit('cheat_hook_builder(thumb)', '''cheat_hook_builder(thumb)

defsymbl(m3wide_actor_hook)
  save_flags()
  store_registers_thumb()
  call_c_function(gpsp_wide_actor)
  load_registers_thumb()
  restore_flags()
  bx lr''')
path.write_text(source)
