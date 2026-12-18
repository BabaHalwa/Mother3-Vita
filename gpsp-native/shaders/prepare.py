# SPDX-License-Identifier: GPL-2.0-only
"""Produce GXM fragments from the local pinned shader references."""
from pathlib import Path
import sys

ref = Path(sys.argv[1])
out = Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
variants = ['', '''
    // Gigaherz LCD3x, public domain
    float2 angle = pixels * 6.2831853;
    float3 phase = 3.14159265 * float3(.5,-.16666667,-.83333333);
    return base * ((32+sin(angle.y))/33) * ((12+sin(angle.x+phase))/13);
''', '''
    // Copyright (C) 2017 Greg Hogan (SoltanGris42), zFast LCD, GPL-2.0-or-later
    float2 delta = abs(f-.5);
    float edge = max(delta.x,delta.y);
    float y = edge*edge;
    return base * (1-14*y*y*(1-2.7*y));
''', '''
    // rsn8887 and Themaister, Sharp Bilinear Simple, public domain
    float2 scale = max(float2(1,1),floor(geometry.zw/geometry.xy));
    float2 region = .5-.5/scale;
    float2 delta = f-.5;
    return tex2D(image,(floor(pixels)+(delta-clamp(delta,-region,region))*scale+.5)*stepuv).rgb;
''', '''
    // Copyright (C) 2001, 2002, 2003, 2004 Andrea Mazzoleni, Scale2x, GNU GPL
    float sx = f.x<.5?-1:1;
    float sy = f.y<.5?-1:1;
    float3 x = tex2D(image,center+float2(sx,0)*stepuv).rgb;
    float3 y = tex2D(image,center+float2(0,sy)*stepuv).rgb;
    float3 nx = tex2D(image,center-float2(sx,0)*stepuv).rgb;
    float3 ny = tex2D(image,center-float2(0,sy)*stepuv).rgb;
    return all(x==y) && any(x!=nx) && any(y!=ny)?x:base;
''']
variants[0]='    return tex2D(image,uv).rgb;'
header='''
float3 effect(float2 uv, float4 geometry, uniform sampler2D image) {
    float2 stepuv=1/geometry.xy;
    float2 pixels=uv*geometry.xy;
    float2 f=frac(pixels);
    float2 center=(floor(pixels)+.5)*stepuv;
    float3 base=tex2D(image,center).rgb;
'''
wrapper='''
float4 main(float2 uv : TEXCOORD0, uniform sampler2D image : TEXUNIT0,
            uniform sampler2D palette : TEXUNIT1, uniform float4 geometry,
            uniform float4 controls) : COLOR {
    float3 color=effect(uv,geometry,image);
#if EFFECT != 0
    float2 center=(floor(uv*geometry.xy)+.5)/geometry.xy;
    color=lerp(float3(tex2D(image,center).rgb),color,controls.x);
#endif
    if (controls.y>.5) {
        float3 rgb=floor(saturate(color)*float3(31,63,31)+.5);
        float index=rgb.r*1024+floor(rgb.g*.5)*32+rgb.b;
        color=tex2D(palette,(float2(fmod(index,256),floor(index/256))+.5)/float2(256,128)).rgb;
    }
    return float4(color,1);
}
'''
sources = [header+body+'\n}\n' for body in variants]
xbr=(ref/'xbr_2x_fast_f.cg').read_text()
start=xbr.index('struct input')
body=xbr[xbr.index('{',xbr.index('float4 main', start)):]
body=body.replace('VAR.texCoord*IN.texture_size','uv*geometry.xy').replace('float4(res, 1.0)','res')
for row in range(3):
    for col,key in enumerate(('x','y','z')):
        body=body.replace(f'VAR.t{row+1}.{key}w',f'uv + float2({col-1},{row-1}) / geometry.xy')
xbr=xbr[:start]+'float3 effect(float2 uv, float4 geometry, uniform sampler2D decal) '+body
sources.append(xbr.replace('#define XBR_SCALE 3.0','#define XBR_SCALE 2.0'))
bicubic=(ref/'bicubic_f.cg').read_text()
start=bicubic.index('float4  main')
body=bicubic[bicubic.index('{',start):].replace('float2(1.0/1280.f, 1.0/720.f)','1/geometry.xy').replace('return float4(line_run','return line_run').replace('columntaps.a,1);','columntaps.a;')
sources.append(bicubic[:start]+'float3 effect(float2 texCoord, float4 geometry, uniform sampler2D texData) '+body)
crt=(ref/'crt_easymode_f.cg').read_text()
start=crt.index('float4 main')
crt=crt[:start]+'float3 effect(float2 coords, float4 geometry, uniform sampler2D tex) : COLOR\n'+crt[crt.index('{',start):]
crt=crt.replace('IN.texture_size','geometry.xy').replace('IN.video_size','geometry.xy').replace('IN.output_size','geometry.zw').replace('coords.x * 2.0 * PI * geometry.xy.x','coords.y * 2.0 * PI * geometry.xy.y').replace('return float4(col * BRIGHT_BOOST, 1.0);','return col * BRIGHT_BOOST;')
crt=crt.replace('uniform sampler2D tex) : COLOR','uniform sampler2D tex)').replace('#define ENABLE_LANCZOS 1','#define ENABLE_LANCZOS 0')
sources.append(crt)
for i,source in enumerate(sources):
    (out/f'{i}.cg').write_text(f'#define EFFECT {i}\n'+source+wrapper)
