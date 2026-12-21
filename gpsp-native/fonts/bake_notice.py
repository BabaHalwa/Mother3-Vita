# SPDX-License-Identifier: GPL-2.0-only
"""Prebake regular, emphasis and oblique notice faces from bundled fonts."""
import json,struct,zlib
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
root=Path(__file__).resolve().parent
rows=json.loads((root.parent/'locales/catalog.json').read_text(encoding='utf-8'))
chars=set(range(32,127))
for row in rows:
    if row['key'].startswith('hq_audio_'):
        for key,value in row.items():
            if key!='key':chars.update(map(ord,value))
codes=sorted(chars)
size=768;atlas=Image.new('L',(size,size));metrics=bytearray();x=y=2;line=0
for name,points,oblique in [('dejavu.ttf',20,False),('fredoka-semibold.ttf',20,False),('dejavu.ttf',18,True)]:
    font=ImageFont.truetype(str(root/name),points)
    fallback=ImageFont.truetype(str(root/'dejavu.ttf'),points)
    from fontTools.ttLib import TTFont
    coverage=TTFont(root/name).getBestCmap()
    for code in codes:
        face=font if code in coverage else fallback
        stroke=int(name=='fredoka-semibold.ttf' and code not in coverage)
        char=chr(code);left,top,right,bottom=face.getbbox(char,anchor='ls',stroke_width=stroke)
        w,h=right-left,bottom-top
        glyph=Image.new('L',(w+6,h));ImageDraw.Draw(glyph).text((-left,-top),char,font=face,fill=255,anchor='ls',stroke_width=stroke,stroke_fill=255)
        if oblique and h:
            glyph=glyph.transform(glyph.size,Image.Transform.AFFINE,(1,.18,-.18*h,0,1,0),resample=Image.Resampling.BICUBIC)
        w=glyph.width
        if x+w+2>size:x,y,line=2,y+line+2,0
        assert y+h+2<=size
        atlas.paste(glyph,(x,y));metrics+=struct.pack('<HHBBbbH',x,y,w,h,left,top,round(face.getlength(char)*64))
        x+=w+2;line=max(line,h)
pixels=atlas.tobytes();payload=struct.pack('<'+'I'*len(codes),*codes)+metrics
(root/'notice.bin').write_bytes(struct.pack('<6I',0x4e334d56,size,size,len(codes),3,zlib.crc32(payload+pixels))+payload+zlib.compress(pixels,9))
print(f'Notice atlas: {len(codes)} glyphs x 3 faces, {size}x{size}')
