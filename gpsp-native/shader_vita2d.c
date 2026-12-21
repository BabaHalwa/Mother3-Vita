// SPDX-License-Identifier: GPL-2.0-only
// Extend the pinned libvita2d translation unit to share its GXM patcher.
#include "vita2d_safe.c"
#include <malloc.h>
#include <stdbool.h>
#include <stdio.h>

extern const uint16_t gba_cc_lut[32768];
static unsigned gxm_allocation_failures;
void m3_gxm_allocation_failed(void) { ++gxm_allocation_failures; }
unsigned m3_gxm_failures(void) { return gxm_allocation_failures; }
static vita2d_texture *palette_texture;
static struct DisplayProgram {
    SceGxmProgram *gxp;
    SceGxmShaderPatcherId id;
    SceGxmFragmentProgram *fragment;
    const SceGxmProgramParameter *geometry, *controls;
} display_programs[5];

static void destroy_display_program(struct DisplayProgram *program) {
    if (program->fragment) sceGxmShaderPatcherReleaseFragmentProgram(shaderPatcher,program->fragment);
    if (program->id) sceGxmShaderPatcherUnregisterProgram(shaderPatcher,program->id);
    free(program->gxp);
    memset(program,0,sizeof(*program));
}

void m3_display_fini(void) {
    for (unsigned i=0;i<5;++i) destroy_display_program(&display_programs[i]);
    if (palette_texture) vita2d_free_texture(palette_texture);
    palette_texture=NULL;
}

void m3_display_init(void) {
    palette_texture=vita2d_create_empty_texture_format(256,128,SCE_GXM_TEXTURE_FORMAT_R5G6B5);
    if (!palette_texture) return;
    uint8_t *pixels=vita2d_texture_get_datap(palette_texture);
    const unsigned pitch=vita2d_texture_get_stride(palette_texture);
    for (unsigned y=0;y<128;++y) memcpy(pixels+y*pitch,gba_cc_lut+y*256,512);
    vita2d_texture_set_filters(palette_texture,SCE_GXM_TEXTURE_FILTER_POINT,SCE_GXM_TEXTURE_FILTER_POINT);

    unsigned available=0;
    for (unsigned i=0;i<5;++i) {
        char path[32];
        snprintf(path,sizeof(path),"app0:shaders/%u.gxp",i);
        FILE *file=fopen(path,"rb");
        if (!file) continue;
        struct DisplayProgram *program=&display_programs[i];
        if (fseek(file,0,SEEK_END)==0) {
            const long size=ftell(file);
            if (size>=64 && size<=65536 && fseek(file,0,SEEK_SET)==0) {
                program->gxp=memalign(16,size);
                if (program->gxp && fread(program->gxp,size,1,file)==1 &&
                    sceGxmProgramCheck(program->gxp)>=0 &&
                    sceGxmShaderPatcherRegisterProgram(shaderPatcher,program->gxp,&program->id)>=0 &&
                    sceGxmShaderPatcherCreateFragmentProgram(shaderPatcher,program->id,
                        SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,SCE_GXM_MULTISAMPLE_NONE,NULL,
                        textureVertexProgramGxp,&program->fragment)>=0) {
                    program->geometry=sceGxmProgramFindParameterByName(program->gxp,"geometry");
                    program->controls=sceGxmProgramFindParameterByName(program->gxp,"controls");
                }
            }
        }
        fclose(file);
        if (program->fragment && program->controls) available|=1u<<i;
        else destroy_display_program(program);
    }
    fprintf(stderr,"display shader availability=0x%02x\n",available);
}

bool m3_display_draw(const vita2d_texture *texture,float x,float y,float scale,
                     unsigned mode,bool color,unsigned intensity) {
    if (!intensity) mode=0;
    if (mode>=5 || (!color && !mode) || !palette_texture) return false;
    const struct DisplayProgram *program=&display_programs[mode];
    if (!texture || !program->fragment || !program->controls || !vita2d_get_linear_indices()) return false;
    const float w=vita2d_texture_get_width(texture),h=vita2d_texture_get_height(texture);
    vita2d_texture_vertex *quad=vita2d_pool_memalign(4*sizeof(*quad),16);
    if (!quad) return false;
    quad[0]=(vita2d_texture_vertex){x,y,.5f,0,0};
    quad[1]=(vita2d_texture_vertex){x+w*scale,y,.5f,1,0};
    quad[2]=(vita2d_texture_vertex){x,y+h*scale,.5f,0,1};
    quad[3]=(vita2d_texture_vertex){x+w*scale,y+h*scale,.5f,1,1};
    SceGxmTexture input=texture->gxm_tex;
    if (mode) {
        sceGxmTextureSetUAddrMode(&input,SCE_GXM_TEXTURE_ADDR_CLAMP);
        sceGxmTextureSetVAddrMode(&input,SCE_GXM_TEXTURE_ADDR_CLAMP);
        const SceGxmTextureFilter filter=mode==3?SCE_GXM_TEXTURE_FILTER_LINEAR:SCE_GXM_TEXTURE_FILTER_POINT;
        sceGxmTextureSetMinFilter(&input,filter);
        sceGxmTextureSetMagFilter(&input,filter);
    }
    sceGxmSetVertexProgram(_vita2d_context,_vita2d_textureVertexProgram);
    sceGxmSetFragmentProgram(_vita2d_context,program->fragment);
    void *vertices=NULL,*fragment=NULL;
    if (sceGxmReserveVertexDefaultUniformBuffer(_vita2d_context,&vertices)<0 ||
        sceGxmReserveFragmentDefaultUniformBuffer(_vita2d_context,&fragment)<0 || !vertices || !fragment) {
        m3_gxm_allocation_failed(); return false;
    }
    if (sceGxmSetUniformDataF(vertices,_vita2d_textureWvpParam,0,16,_vita2d_ortho_matrix)<0) return false;
    const float geometry[]={w,h,w*scale,h*scale};
    const float controls[]={intensity/100.f,color?1.f:0.f,0,0};
    if (program->geometry && sceGxmSetUniformDataF(fragment,program->geometry,0,4,geometry)<0) return false;
    if (sceGxmSetUniformDataF(fragment,program->controls,0,4,controls)<0) return false;
    sceGxmSetFragmentTexture(_vita2d_context,0,&input);
    sceGxmSetFragmentTexture(_vita2d_context,1,&palette_texture->gxm_tex);
    sceGxmSetVertexStream(_vita2d_context,0,quad);
    return sceGxmDraw(_vita2d_context,SCE_GXM_PRIMITIVE_TRIANGLE_STRIP,SCE_GXM_INDEX_FORMAT_U16,
                       vita2d_get_linear_indices(),4)>=0;
}
