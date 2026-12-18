#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Apply allocation guards to build-local copies of the pinned Vita2D sources."""
from pathlib import Path
import re
import sys

root, output = map(Path, sys.argv[1:])
output.mkdir(parents=True, exist_ok=True)
prefix = '#include <stdint.h>\nextern void m3_gxm_allocation_failed(void);\n'
for name in ('vita2d_draw.c', 'vita2d_texture.c', 'vita2d.c'):
    source = (root / name).read_text()
    if name != 'vita2d.c':
        pattern = r'((?:vita2d_color_vertex|vita2d_texture_vertex|uint16_t) \*(\w+) =[^;]*vita2d_pool_memalign\([^;]*;)'
        source, count = re.subn(pattern, lambda m: m[1] + '\n\tif (!' + m[2] + ') return;', source)
        assert count == (6 if name == 'vita2d_draw.c' else 7), (name, count)
        source = re.sub(r'void \*(vertexDefaultBuffer|vertex_wvp_buffer|texture_tint_color_buffer);',
                        r'void *\1 = NULL;', source)
        source = re.sub(r'\tsceGxmReserveVertexDefaultUniformBuffer\(_vita2d_context, &(\w+)\);',
                        r'\tif (sceGxmReserveVertexDefaultUniformBuffer(_vita2d_context, &\1)<0 || !\1) { m3_gxm_allocation_failed(); return; }', source)
        if name=='vita2d_draw.c':
            source=re.sub(r'\tsceGxmSetUniformDataF\(([^;]+)\);',
                r'\tif (sceGxmSetUniformDataF(\1)<0) { m3_gxm_allocation_failed(); return; }',source)
        source=re.sub(r'((?:static inline )?void (?:vita2d_draw_(?:line|rectangle|array|array_textured)|draw_texture_\w*generic)\([^{}]*\)\n\{)',
            r'\1\n\tif (!vita2d_get_linear_indices()) { m3_gxm_allocation_failed(); return; }',source)
        source = source.replace('void vita2d_draw_array(SceGxmPrimitiveType mode, const vita2d_color_vertex *vertices, size_t count)\n{',
            'void vita2d_draw_array(SceGxmPrimitiveType mode, const vita2d_color_vertex *vertices, size_t count)\n{\n\tif (!vertices || !count || count>UINT16_MAX) return;')
        if name == 'vita2d_texture.c':
            source = source.replace('static inline void set_texture_wvp_uniform()', 'static inline int set_texture_wvp_uniform()')
            source = source.replace('static inline void set_texture_tint_color_uniform(unsigned int color)',
                                    'static inline int set_texture_tint_color_uniform(unsigned int color)')
            a, b = source.index('static inline int set_texture_wvp_uniform()'), source.index('static inline void draw_texture_generic')
            helpers = source[a:b].replace('return;', 'return 0;')
            helpers = helpers.replace('sceGxmSetUniformDataF(vertex_wvp_buffer, _vita2d_textureWvpParam, 0, 16, _vita2d_ortho_matrix);',
                'if (sceGxmSetUniformDataF(vertex_wvp_buffer, _vita2d_textureWvpParam, 0, 16, _vita2d_ortho_matrix)<0) return 0;\n\treturn 1;')
            helpers = helpers.replace('sceGxmReserveFragmentDefaultUniformBuffer(_vita2d_context, &texture_tint_color_buffer);',
                'if (sceGxmReserveFragmentDefaultUniformBuffer(_vita2d_context, &texture_tint_color_buffer)<0 || !texture_tint_color_buffer) { m3_gxm_allocation_failed(); return 0; }')
            helpers, replaced = re.subn(r'float \*tint_color = vita2d_pool_memalign\([^;]*;', 'float tint_color[4];', helpers)
            assert replaced == 1
            helpers = helpers.replace('sceGxmSetUniformDataF(texture_tint_color_buffer, _vita2d_textureTintColorParam, 0, 4, tint_color);',
                'if (sceGxmSetUniformDataF(texture_tint_color_buffer, _vita2d_textureTintColorParam, 0, 4, tint_color)<0) return 0;\n\treturn 1;')
            source = source[:a] + helpers + source[b:]
            source = source.replace('set_texture_wvp_uniform();', 'if (!set_texture_wvp_uniform()) return;')
            source = source.replace('set_texture_tint_color_uniform(color);', 'if (!set_texture_tint_color_uniform(color)) return;')
            source = source.replace('size_t count, unsigned int color)\n{',
                'size_t count, unsigned int color)\n{\n\tif (!texture || !vertices || !count || count>UINT16_MAX) return;')
    else:
        source=source.replace('void *color_buffer;', 'void *color_buffer = NULL;')
        source=source.replace('sceGxmReserveFragmentDefaultUniformBuffer(_vita2d_context, &color_buffer);',
            'if (sceGxmReserveFragmentDefaultUniformBuffer(_vita2d_context, &color_buffer)<0 || !color_buffer || !clearVertices || !linearIndices) { m3_gxm_allocation_failed(); return; }')
        source=source.replace('sceGxmSetUniformDataF(color_buffer, _vita2d_clearClearColorParam, 0, 4, clear_color);',
            'if (sceGxmSetUniformDataF(color_buffer, _vita2d_clearClearColorParam, 0, 4, clear_color)<0) { m3_gxm_allocation_failed(); return; }')
        begin = source.index('void *vita2d_pool_malloc(')
        end = source.index('unsigned int vita2d_pool_free_space()', begin)
        source = source[:begin] + '''void *vita2d_pool_malloc(unsigned int size) {
    return vita2d_pool_memalign(size, 1);
}
void *vita2d_pool_memalign(unsigned int size, unsigned int alignment) {
    if (!alignment || alignment > 0x40000000u) { m3_gxm_allocation_failed(); return NULL; }
    unsigned int power=1;
    while (power<alignment) power<<=1;
    if (pool_addr && pool_index<=pool_size && power-1<=UINT32_MAX-pool_index) {
        unsigned int next=(pool_index+power-1)&~(power-1);
        if (next<=pool_size && size<=pool_size-next) {
            void *result=(uint8_t *)pool_addr+next;
            pool_index=next+size;
            return result;
        }
    }
    m3_gxm_allocation_failed();
    return NULL;
}
''' + source[end:]
        marker='\t\t&poolUid);'
        assert source.count(marker)==1
        source=source.replace(marker,marker+'''
    if (!pool_addr && pool_size>256*1024) {
        pool_size=256*1024;
        pool_addr=gpu_alloc(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,pool_size,sizeof(void *),SCE_GXM_MEMORY_ATTRIB_READ,&poolUid);
    }
''')
        source=source.replace('\tvita2d_initialized = 1;\n\treturn 1;',
            '\tvita2d_initialized = 1;\n\tif (!pool_addr) { vita2d_fini(); return 0; }\n\treturn 1;')
    target=output / name.replace('.c', '_safe.c')
    data=prefix+source
    if not target.exists() or target.read_text()!=data:
        target.write_text(data)
