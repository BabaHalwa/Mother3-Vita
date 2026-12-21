# SPDX-License-Identifier: GPL-2.0-only
"""Supplement the unchanged ASCII atlas with only catalog-required Unicode."""
import json, struct, zlib
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont
root=Path(__file__).resolve().parent
catalog=json.loads((root.parent/'locales/catalog.json').read_text(encoding='utf-8'))
chars={ord(c) for row in catalog for k,s in row.items() if k!='key' for c in s if ord(c)>126}
chars.update(map(ord,'EspañolFrançaisPortuguês (Brasil)Русский'))
chars.add(0xfffd)
codes=sorted(chars)
faces=[('fredoka-bold.ttf',46),('fredoka-bold.ttf',34),('fredoka-semibold.ttf',26),('fredoka-semibold.ttf',22),('fredoka-semibold.ttf',18),('pixelify.ttf',18),('pixelify.ttf',22)]
coverage={n:TTFont(root/n).getBestCmap() for n in {n for n,_ in faces}|{'dejavu.ttf'}}
size=768
image=Image.new('L',(size,size));draw=ImageDraw.Draw(image);metrics=bytearray();x=y=2;line=0
for name,points in faces:
 fonts={n:ImageFont.truetype(str(root/n),points) for n in (name,'dejavu.ttf')}
 for code in codes:
  chosen=name if code in coverage[name] else 'dejavu.ttf'
  assert code in coverage[chosen],hex(code)
  font=fonts[chosen];char=chr(code)
  left,top,right,bottom=font.getbbox(char,anchor='ls');w,h=right-left,bottom-top
  if x+w+2>size:x,y,line=2,y+line+2,0
  assert y+h+2<=size,'Atlas is full'
  draw.text((x-left,y-top),char,font=font,fill=255,anchor='ls')
  metrics+=struct.pack('<HHBBbbH',x,y,w,h,left,top,round(font.getlength(char)*64))
  x+=w+2;line=max(line,h)
pixels=image.tobytes();payload=struct.pack('<'+'I'*len(codes),*codes)+metrics
header=struct.pack('<6I',0x55334d56,size,size,len(codes),7,zlib.crc32(payload+pixels))
(root/'unicode.bin').write_bytes(header+payload+zlib.compress(pixels,9))
print(f'{len(codes)} non-ASCII glyphs x 7 faces; {size}x{size}; ASCII atlas unchanged')
