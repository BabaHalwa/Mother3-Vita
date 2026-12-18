#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
from pathlib import Path
import os, sys, subprocess, tempfile
os.chdir(Path(__file__).resolve().parent.parent)
p=Path('build-gpsp-wide/test-draw-pool'); p.mkdir(parents=True,exist_ok=True)
inc=p/'include';inc.mkdir(exist_ok=True)
(inc/'psp2').mkdir(exist_ok=True)
(inc/'psp2'/'ctrl.h').write_text(r'''#pragma once
#define SCE_CTRL_SELECT 1
#define SCE_CTRL_START 8
#define SCE_CTRL_UP 16
#define SCE_CTRL_DOWN 64
#define SCE_CTRL_LEFT 128
#define SCE_CTRL_RIGHT 32
#define SCE_CTRL_LTRIGGER 256
#define SCE_CTRL_RTRIGGER 512
#define SCE_CTRL_TRIANGLE 4096
#define SCE_CTRL_CIRCLE 8192
#define SCE_CTRL_CROSS 16384
#define SCE_CTRL_SQUARE 32768
''')
base=r'''#pragma once
#include <vector>
#define RGBA8(r,g,b,a) ((unsigned(r)&255)|((unsigned(g)&255)<<8)|((unsigned(b)&255)<<16)|((unsigned(a)&255)<<24))
#define SCE_GXM_TEXTURE_FILTER_LINEAR 1
struct vita2d_texture { unsigned w,h,id; std::vector<unsigned> data; };
void vita2d_draw_rectangle(float,float,float,float,unsigned);
void vita2d_draw_line(float,float,float,float,unsigned);
void vita2d_draw_fill_circle(float,float,float,unsigned);
void vita2d_draw_texture_tint_scale(const vita2d_texture*,float,float,float,float,unsigned);
void vita2d_draw_texture_scale(const vita2d_texture*,float,float,float,float);
void vita2d_draw_texture_tint(const vita2d_texture*,float,float,unsigned);
void vita2d_draw_texture_tint_part(const vita2d_texture*,float,float,float,float,float,float,unsigned);
vita2d_texture* vita2d_create_empty_texture(unsigned,unsigned);
void* vita2d_texture_get_datap(vita2d_texture*);
unsigned vita2d_texture_get_stride(const vita2d_texture*);
void vita2d_texture_set_filters(vita2d_texture*,int,int);
void vita2d_free_texture(vita2d_texture*);
int vita2d_get_clipping_enabled();
void vita2d_enable_clipping();
void vita2d_set_clip_rectangle(int,int,int,int);
void vita2d_disable_clipping();
void vita2d_draw_texture_tint_part_scale(const vita2d_texture*,float,float,float,float,float,float,float,float,unsigned);
'''.replace('std::vector<unsigned> data;','std::vector<unsigned> data; unsigned gxm_tex=0;')
base+='''
#include <cstdint>
void vita2d_draw_texture_rotate_hotspot(const vita2d_texture*,float,float,float,float,float);
void vita2d_draw_texture_tint_rotate_hotspot(const vita2d_texture*,float,float,float,float,float,unsigned);
using SceGxmPrimitiveType=int;
struct vita2d_color_vertex {float x,y,z;unsigned color;};
struct vita2d_texture_vertex {float x,y,z,u,v;};
void* vita2d_pool_memalign(unsigned,unsigned);
void* vita2d_pool_malloc(unsigned);
unsigned vita2d_pool_free_space();
void vita2d_pool_reset();
uint16_t* vita2d_get_linear_indices();
unsigned vita2d_texture_get_width(const vita2d_texture*);
unsigned vita2d_texture_get_height(const vita2d_texture*);
'''
(inc/'vita2d.h').write_text(base)
(inc/'shared.h').write_text('')
(inc/'psp2'/'io').mkdir(exist_ok=True)
(inc/'psp2'/'io'/'stat.h').write_text('''#pragma once
#include <sys/stat.h>
using SceIoStat=struct stat;
#define sceIoGetstat ::stat
#define sceIoMkdir mkdir
''')
(inc/'psp2'/'io'/'fcntl.h').write_text('''#pragma once
#include <fcntl.h>
#include <unistd.h>
#include <cstdio>
#define SCE_O_WRONLY O_WRONLY
#define SCE_O_CREAT O_CREAT
#define SCE_O_TRUNC O_TRUNC
#define sceIoOpen open
#define sceIoClose close
#define sceIoWrite write
#define sceIoRename std::rename
#define sceIoRemove unlink
inline int sceIoSyncByFd(int fd,int){return fsync(fd);}
''')
head=r'''
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include "quick_menu.h"
#include "persistence.h"
#include <filesystem>
static int _vita2d_context,_vita2d_colorVertexProgram,_vita2d_colorFragmentProgram,
 _vita2d_colorWvpParam,_vita2d_textureVertexProgram,_vita2d_textureFragmentProgram,
 _vita2d_textureTintFragmentProgram,_vita2d_textureWvpParam,_vita2d_textureTintColorParam;
static float _vita2d_ortho_matrix[16];
enum {SCE_GXM_POLYGON_MODE_POINT,SCE_GXM_POLYGON_MODE_LINE,SCE_GXM_POLYGON_MODE_TRIANGLE_FILL,
 SCE_GXM_PRIMITIVE_POINTS,SCE_GXM_PRIMITIVE_LINES,SCE_GXM_PRIMITIVE_TRIANGLE_STRIP,
 SCE_GXM_INDEX_FORMAT_U16,SCE_GXM_PRIMITIVE_TRIANGLE_FAN};
alignas(64) static unsigned char memory[1024*1024];
static void* pool_addr=memory;
static unsigned pool_index=0,pool_size=sizeof memory,failures=0,draws=0,uniform_fault=0;
static bool uncached=false,null_indices=false;
void m3_gxm_allocation_failed(){++failures;}
uint16_t* vita2d_get_linear_indices(){static uint16_t indices[65536];return null_indices?nullptr:indices;}
int sceGxmSetVertexProgram(int,int){return 0;}
int sceGxmSetFragmentProgram(int,int){return 0;}
int sceGxmSetFrontPolygonMode(int,int){return 0;}
int sceGxmSetBackPolygonMode(int,int){return 0;}
int sceGxmSetFragmentTexture(int,int,const void*){return 0;}
int sceGxmSetVertexStream(int,int,const void* vertices){assert(vertices);return 0;}
int uniform(void** out){static float data[16];*out=uniform_fault?nullptr:data;return uniform_fault==1?-1:0;}
int sceGxmReserveVertexDefaultUniformBuffer(int,void** out){return uniform(out);}
int sceGxmReserveFragmentDefaultUniformBuffer(int,void** out){return uniform(out);}
int sceGxmSetUniformDataF(void* p,int,int,int,const float*){assert(p);return 0;}
int sceGxmDraw(int,int,int,const void* indices,unsigned count){assert(indices&&count<=65535);++draws;return 0;}
unsigned vita2d_texture_get_width(const vita2d_texture* t){assert(t);return t->w;}
unsigned vita2d_texture_get_height(const vita2d_texture* t){assert(t);return t->h;}
vita2d_texture* vita2d_create_empty_texture(unsigned w,unsigned h){
 if(uncached && w==320 && h==80)return nullptr;
 return new vita2d_texture{w,h,0,std::vector<unsigned>(w*h)};
}
void* vita2d_texture_get_datap(vita2d_texture* t){return t->data.data();}
unsigned vita2d_texture_get_stride(const vita2d_texture* t){return t->w*4;}
void vita2d_texture_set_filters(vita2d_texture*,int,int){}
void vita2d_free_texture(vita2d_texture* t){delete t;}
int vita2d_get_clipping_enabled(){return 0;}
void vita2d_enable_clipping(){}
void vita2d_disable_clipping(){}
void vita2d_set_clip_rectangle(int,int,int,int){}
'''
safe=p/'safe'
subprocess.run([sys.executable,'gpsp-native/prepare_vita2d.py','audit-src/libvita2d/libvita2d/source',str(safe)],check=True)
core=(safe/'vita2d_safe.c').read_text()
core=core[core.index('void *vita2d_pool_malloc('):core.index('void vita2d_set_blend_mode_add')]
draw=(safe/'vita2d_draw_safe.c').read_text()
texture=(safe/'vita2d_texture_safe.c').read_text()
texture=texture[texture.index('static inline void set_texture_program()'):]
test=r'''
unsigned exercise(bool cache,unsigned capacity){
 uncached=!cache;pool_size=capacity;
 quick::Menu menu;assert(menu.init());
 for(auto& bank:menu.settings.touch.bindings)for(auto& b:bank)b={front::Shortcut::shader,front::Shortcut::color};
 unsigned peak=0,start=failures;std::uint64_t now=1000000;
 auto frame=[&](unsigned delay){pool_index=0;now+=delay;menu.animate(now);menu.draw();menu.draw_auto_save();peak=std::max(peak,pool_index);};
 menu.animate(now);menu.open_page(quick::Page::touch);
 menu.take_sound();menu.auto_save_started();assert(menu.take_sound()==quick::Sound::none);
 for(unsigned repeat=0;repeat<6;++repeat){
  for(unsigned layout=0;layout<5;++layout){
   menu.settings.touch.layout=layout;menu.open_page(quick::Page::touch);
   for(unsigned i=0;i<8;++i){frame(33000);menu.input(i%2?SCE_CTRL_RIGHT:SCE_CTRL_DOWN);}
   menu.input(SCE_CTRL_CIRCLE);frame(17000);menu.open_page(quick::Page::touch);frame(33000);
  }
 }
 // Corrupted runtime selectors are repaired before any cache/zone lookup.
 menu.settings.touch.layout=255;menu.settings.touch.bindings[1][3].dual=front::Shortcut(255);
 frame(33000);assert(menu.settings.valid() && menu.dirty);
 menu.shutdown();
 printf("pool cache=%u capacity=%u peak=%u rejected_allocations=%u\n",cache,capacity,peak,failures-start);
 if(capacity>=1024*1024)assert(failures==start);
 else if(!cache)assert(failures>start);
 return peak;
}
int main(){
 auto legacy=exercise(false,65536);(void)legacy;
 auto raw=exercise(false,1024*1024);
 auto cached=exercise(true,1024*1024);assert(cached<raw);
 // Reopening from a fresh application instance uses a new, owned atlas.
 exercise(true,1024*1024);
 std::filesystem::create_directories("ux0:data/mother3");
 for(unsigned layout=0;layout<5;++layout){
  persistence::Job preferences;preferences.write_settings=true;
  preferences.settings.touch.layout=layout;preferences.settings.shader=7;preferences.settings.volume=37;
  preferences.run();assert(preferences.settings_saved);
  quick::Menu restarted;assert(persistence::load_settings(restarted.settings));
  assert(restarted.settings.touch.layout==layout && restarted.settings.shader==7 && restarted.settings.volume==37);
  assert(restarted.init());pool_index=0;restarted.animate(1000000);
  restarted.open_page(quick::Page::touch);restarted.animate(1300000);restarted.draw();
  restarted.toggle();restarted.animate(1600000);restarted.toggle();
  pool_index=0;restarted.animate(1900000);restarted.draw();
  assert(restarted.settings.touch.layout==layout);restarted.shutdown();
 }
 // Force failures at vertex, secondary index and uniform reservations.
 pool_size=0;pool_index=0;
 vita2d_draw_line(0,0,2,2,0);vita2d_draw_fill_circle(0,0,2,0);vita2d_draw_rectangle(0,0,2,2,0);
 vita2d_draw_pixel(0,0,0);
 auto* tex=vita2d_create_empty_texture(40,40);
 vita2d_draw_texture_tint_scale(tex,0,0,1,1,0xffffffffu);
 pool_size=1616;pool_index=0;vita2d_draw_fill_circle(0,0,2,0);assert(pool_index==1616);
 pool_size=1024*1024;
 for(unsigned fault:{1u,2u}){
  pool_index=0;uniform_fault=fault;unsigned before=draws;
  vita2d_draw_rectangle(0,0,2,2,0);vita2d_draw_texture_tint_scale(tex,0,0,1,1,0xffffffffu);
  assert(draws==before);
 }
 uniform_fault=0;null_indices=true;pool_index=0;
 auto before=draws;vita2d_draw_line(0,0,2,2,0);vita2d_draw_texture_tint_scale(tex,0,0,1,1,0xffffffffu);assert(draws==before);
 vita2d_free_texture(tex);
 puts("Real guarded Vita2D draw paths: pool/index/uniform failure injection and animated editor stress passed");
}
'''
(p/'test.cpp').write_text(head+core+draw+texture+test)
subprocess.run(['c++','-std=c++17','-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-I'+str(inc),'-Igpsp-native',str(p/'test.cpp'),'gpsp-native/quick_menu.cpp','gpsp-native/persistence.cpp','-lz','-o',str(p/'test')],check=True)
with tempfile.TemporaryDirectory() as temp:
    os.symlink(Path('gpsp-native/fonts').resolve(),Path(temp)/'app0:fonts')
    subprocess.run([str((p/'test').resolve())],cwd=temp,check=True)
