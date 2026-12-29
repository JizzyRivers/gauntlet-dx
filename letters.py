"""letters.py FONT.ttf: makes src/gd_letters.h from the open font Archivo (fonts/Archivo-OFL.txt)"""
import sys
from PIL import Image, ImageDraw, ImageFont
out=['/* made by letters.py from the font Archivo, SIL Open Font License 1.1: fonts/Archivo-OFL.txt */','typedef struct gd_letter { unsigned short at; unsigned char w, h; signed char x, y; unsigned char step; } gd_letter;','typedef struct gd_font { int height; gd_letter letters[95]; } gd_font;'];S=bytearray();F=[]
for name,size,axes in(('gd_small',17,(600,85)),('gd_large',25,(700,90))):
    f=ImageFont.truetype(sys.argv[1],size)
    try:
        want={b'Weight':axes[0],b'Width':axes[1]};f.set_variation_by_axes([want.get(a['name'],a['default']) for a in f.get_variation_axes()])
    except OSError:pass
    L=[]
    for c in map(chr,range(32,127)):
        x0,y0,x1,y1=f.getbbox(c);w,h=max(0,x1-x0),max(0,y1-y0);at=len(S)
        if w and h:
            i=Image.new('L',(w,h));ImageDraw.Draw(i).text((-x0,-y0),c,255,font=f);S+=i.tobytes()
        L.append(f'{{{at},{w},{h},{x0},{y0},{round(f.getlength(c))}}}')
    F.append(f'static const gd_font {name} = {{ {size}, {{ {", ".join(L)} }} }};')
assert len(S)<65536
out+=['static const unsigned char gd_shades[] = {',*(','.join(map(str,S[i:i+40]))+',' for i in range(0,len(S),40)),'};']+F
open('src/gd_letters.h','w').write('\n'.join(out)+'\n');print(len(S),'bytes of shades')
