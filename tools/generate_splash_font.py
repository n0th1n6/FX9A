#!/usr/bin/env python3
"""Generate the flash-resident 32x48 uppercase/digit splash glyph atlas."""
import argparse
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageOps
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--font',type=Path,required=True)
a=p.parse_args()
font=ImageFont.truetype(str(a.font),256)
glyphs=[]
for char in ' ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789':
    canvas=Image.new('1',(32,48))
    if char != ' ':
        bounds=font.getbbox(char)
        raw=Image.new('L',(bounds[2]-bounds[0],bounds[3]-bounds[1]))
        ImageDraw.Draw(raw).text((-bounds[0],-bounds[1]),char,font=font,fill=255)
        raw=ImageOps.contain(raw.crop(raw.getbbox()),(32,48),Image.Resampling.LANCZOS)
        raw=raw.point(lambda v:255 if v>=128 else 0).convert('1')
        canvas.paste(raw,((32-raw.width)//2,(48-raw.height)//2))
    glyphs.append(canvas)
lines=['/* Generated Arial Narrow Bold glyphs: 37 x 32x48, 1bpp MSB first. */',
       '#ifndef FX9A_SPLASH_FONT_H','#define FX9A_SPLASH_FONT_H','#include <stdint.h>',
       'static const uint8_t splash_font[37][192] = {']
for glyph in glyphs:
    lines.append('{')
    data=glyph.tobytes()
    for i in range(0,len(data),16):lines.append(','.join(f'0x{v:02x}' for v in data[i:i+16])+',')
    lines.append('},')
lines+=['};','#endif','']
Path('RadioStation/BSP/splash_font.h').write_text('\n'.join(lines))
preview=Image.new('1',(256,64))
for i,char in enumerate('4G1ZYS'):
    preview.paste(glyphs[' ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'.index(char)],(22+i*36,8))
preview.save('docs/splash-preview.png')
