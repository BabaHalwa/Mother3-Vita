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
extern int gpsp_wide_measure;
void gpsp_wide_begin(void);
unsigned gpsp_wide_clock(void);
bool gpsp_wide_center_ui(void);
bool gpsp_wide_party_hud_object(unsigned attr0, unsigned attr2);
void gpsp_wide_text(unsigned bg, int x, unsigned y, unsigned count, unsigned char *pixels);
bool gpsp_wide_sky(unsigned bg);
unsigned gpsp_wide_sky_x(int x);
const unsigned char *gpsp_wide_sky_coordinates(void);
}
static int wide_bias;
static bool wide_pass;
static bool sky_cached;
static u16 sky_source[240];

''' + source[index:]

index = source.index('template<typename stype, rendtype rdtype, bool isbase>\nstatic void render_scanline_text(')
source = source[:index] + '''template<typename dtype, rendtype rdtype, bool isbase>
static inline void rend_pix_8bpp(dtype *, u8, u32, u32, const u16 *);

''' + source[index:]
edit('  // Tile mode has 4 and 8 bpp modes.', '''  if (gpsp_wide_sky(layer)) {
    if (!sky_cached) {
      render_scanline_text_fast<u16, INDXCOLOR, true, false>(layer, 0, 240, sky_source, paltbl);
      sky_cached = true;
    }
    stype *dest = (stype *)scanline + start;
    const u8 *coordinates = gpsp_wide_sky_coordinates();
    const u32 backdrop_flags = color_flags(5), layer_flags = color_flags(layer);
    for (u32 i = 0; i < end - start; ++i) {
      const u8 index = sky_source[coordinates[wide_bias + (int)start + i + 22]] & 255;
      rend_pix_8bpp<stype, rdtype, isbase>(dest + i, index, backdrop_flags, layer_flags, paltbl);
    }
    return;
  }
  // Keep the predecessor's common margin/native dispatch unchanged.
  if (wide_pass) {
    u8 indices[22];
    gpsp_wide_text(layer, wide_bias + (int)start, read_ioreg(REG_VCOUNT), end - start, indices);
    stype *dest = (stype *)scanline + start;
    const u32 backdrop_flags = color_flags(5), layer_flags = color_flags(layer);
    for (u32 i = 0; i < end - start; ++i)
      rend_pix_8bpp<stype, rdtype, isbase>(dest + i, indices[i], backdrop_flags, layer_flags, paltbl);
    return;
  }
  // Tile mode has 4 and 8 bpp modes.''')
edit('(start * dx)', '((s32(start) + wide_bias) * dx)', 2)
edit('(start * dy)', '((s32(start) + wide_bias) * dy)', 2)
edit('    u16 obj_attr1 = eswap16(oamentry->attr1);', '''    u16 obj_attr1 = eswap16(oamentry->attr1);
    if (wide_pass && gpsp_wide_party_hud_object(obj_attr0, eswap16(oamentry->attr2)))
      continue;''')
edit('.obj_x = (s32)((u32)obj_attr1 << 23) >> 23,', '''.obj_x = (wide_pass && (obj_attr1 & 511) < 262
                ? (s32)(obj_attr1 & 511) : (s32)((u32)obj_attr1 << 23) >> 23) - wide_bias,''')
edit('static void order_obj(u32 video_mode)', 'static void order_obj(u32 video_mode, bool margins = false)')
edit('    if(obj_y > 160)\n      obj_y -= 256;', '    if(obj_y > 160 || (margins && obj_y == 160))\n      obj_y -= 256;')
edit('    if (obji.obj_y > 160)\n      obji.obj_y -= 256;', '    if (obji.obj_y > 160 || (wide_pass && obji.obj_y == 160))\n      obji.obj_y -= 256;')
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
  }
  if (gpsp_wide_scanlines == y) ++gpsp_wide_scanlines;
  u16 *out = gpsp_wide_pixels + y * 44;
  if (dispcnt & 0x80) { memset(out, 0xff, 44 * sizeof(u16)); return; }
  const bool sample_time = gpsp_wide_measure;
  const unsigned began = sample_time ? gpsp_wide_clock() : 0;
  if (gpsp_wide_center_ui()) {
    memset(out, 0, 44 * sizeof(u16));
    if (sample_time) gpsp_wide_render_us += gpsp_wide_clock() - began;
    return;
  }
  object_lists = &margin_objects;
  static unsigned previous_mode = 8;
  if ((dispcnt & 0x9000) && (margin_objects_dirty || previous_mode != mode)) {
    order_obj(mode, true);
    margin_objects_dirty = false;
    previous_mode = mode;
  }
  order_layers((dispcnt >> 8) & active_layers[mode], y);
  wide_pass = true;
  for (unsigned side = 0; side < 2; ++side) {
    wide_bias = side ? 240 : -22;
    auto *strip = out + side * 22;
    if (!(dispcnt & 0xe000)) {
      render_scanline_conditional(0, 22, strip);
      continue;
    }
    for (unsigned first = 0, last; first < 22; first = last) {
      const int mask = wide_window_mask(wide_bias + int(first), y, dispcnt);
      // A left margin has no horizontal window boundaries. On the right,
      // only a wrapped start/end or a start above 240 can split the strip.
      last = 22;
      if (side) for (unsigned win = 0; win < 2; ++win) {
        if (!(dispcnt & (0x2000u << win))) continue;
        const u32 h = read_ioreg(REG_WINxH(win));
        const int l = int(h >> 8) - 240, r = int(h & 255) - 240;
        if (l > int(first) && l < int(last)) last = l;
        if (r > int(first) && r < int(last)) last = r;
      }
      if (mask < 0) {
        u16 scratch[2 * GBA_SCREEN_PITCH];
        render_windowobj_pass(scratch, first, last);
        memcpy(strip + first, scratch + first, (last - first) * sizeof(u16));
      } else render_scanline_conditional(first, last, strip, mask);
    }
  }
  wide_pass = false;
  wide_bias = 0;
  object_lists = &native_objects;
  if (sample_time) gpsp_wide_render_us += gpsp_wide_clock() - began;
}

void update_scanline(void)
{
  sky_cached = false;''')
edit('    order_obj(video_mode);\n    reg[OAM_UPDATED] = 0;', '    order_obj(video_mode);\n    margin_objects_dirty = true;\n    reg[OAM_UPDATED] = 0;')
edit('    render_scanline_window(screen_offset);', '''    render_scanline_window(screen_offset);

  if (gpsp_wide_enabled && vcount < 160) render_wide_margins(vcount, video_mode, dispcnt);''')
# Preserve scanline hardware state even when native and margin rasterization
# are skipped. OAM dirty flags remain set until a complete rendered line.
edit('  if(skip_next_frame)\n    return;\n', '''  const bool profile = gpsp_wide_measure && !skip_next_frame;
  const unsigned started = profile ? gpsp_wide_clock() : 0;
  if (!skip_next_frame) {
''')
edit('  if (gpsp_wide_enabled && vcount < 160) render_wide_margins(vcount, video_mode, dispcnt);',
'''  if (profile) gpsp_frontend_native_us += gpsp_wide_clock() - started;
  if (gpsp_wide_enabled && vcount < 160) render_wide_margins(vcount, video_mode, dispcnt);
  }
''')
edit('extern int gpsp_wide_measure;', 'extern int gpsp_wide_measure;\nextern unsigned gpsp_frontend_native_us;')
path.write_text(source)

path = root / 'libretro/libretro.c'
source = path.read_text()
edit('u32 skip_next_frame                          = 0;', '''u32 skip_next_frame                          = 0;
static int frontend_skip_request = -1;
static bool frontend_previously_skipped = false;
unsigned gpsp_frontend_native_us, gpsp_frontend_audio_us;
extern int gpsp_wide_measure;
extern unsigned gpsp_wide_clock(void);
void gpsp_frontend_skip_frame(int skip) { frontend_skip_request = skip; }''')
edit('   /* If frameskip settings have changed, update', '''   /* Apply the one-shot standalone request after all internal selectors. */
   if (frontend_skip_request >= 0)
      skip_next_frame = frontend_skip_request != 0;
   frontend_skip_request = -1;
   if (!skip_next_frame && frontend_previously_skipped)
      reg[OAM_UPDATED] = 1;
   frontend_previously_skipped = skip_next_frame != 0;
   gpsp_frontend_native_us = gpsp_frontend_audio_us = 0;

   /* If frameskip settings have changed, update''')
edit('   audio_run();\n   video_run();', '''   const unsigned audio_started = gpsp_wide_measure ? gpsp_wide_clock() : 0;
   audio_run();
   if (gpsp_wide_measure) gpsp_frontend_audio_us = gpsp_wide_clock() - audio_started;
   video_run();''')
path.write_text(source)

# Observe confirmed visibility calls, cinematic commands and the map decoder.
# gpSP still executes the original Thumb calls and charges their normal cycles.
path = root / 'cpu_threaded.c'
source = path.read_text()
position = source.index('bool translate_block_thumb(u32 pc, bool ram_region)\n{')
before = source[:position]
source = source[position:]
edit('    thumb_base_cycles();', '''    thumb_base_cycles();

#if defined(VITA) && defined(ARM_ARCH)
    extern int gpsp_wide_profile;
    if (gpsp_wide_profile) switch (pc) {
    case 0x080106cc:  // room graphics and decompressed tile data
    case 0x0801de30: case 0x0801df88:  // scripted camera pans
    case 0x0801e2ac: case 0x0801e8fc:  // camera follow and directed movement
    case 0x08020790:                  // full-screen scripted presentation
    case 0x08035600: case 0x080357cc:  // actor-test scope
    case 0x080357d0: case 0x08035820:  // both actual overlap entries
    case 0x08030bd6: case 0x08030be8:  // scenery object returns
    case 0x080356a6: case 0x080356ce: case 0x080356ea: case 0x08035730:
    case 0x08035756: case 0x0803577c: case 0x080357ac: case 0x080357c2:
      ++gpsp_wide_jit_sites;
      translation_ptr = gpsp_wide_emit_actor(translation_ptr, pc);
      break;
    }
#endif''')
path.write_text(before + '''#if defined(VITA) && defined(ARM_ARCH)
extern unsigned gpsp_wide_jit_sites;
// Shared by actual Thumb block translation and the ARM smoke test.
__attribute__((noinline)) u8 *gpsp_wide_emit_actor(u8 *translation_ptr, u32 pc)
{
  generate_update_pc(pc);
  generate_function_far_call(armfn_m3wide_actor);
  return translation_ptr;
}
#endif
''' + source)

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
