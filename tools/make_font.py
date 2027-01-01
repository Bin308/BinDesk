"""Export compact 4-bit glyph masks from Nunito Bold. Usage: python make_font.py Nunito_700Bold.ttf"""
from pathlib import Path
from PIL import ImageFont
import sys
root=Path(__file__).resolve().parents[1]/'firmware'/'BinDesk'
vietnamese='áàảãạăắằẳẵặâấầẩẫậđéèẻẽẹêếềểễệíìỉĩịóòỏõọôốồổỗộơớờởỡợúùủũụưứừửữựýỳỷỹỵ'
characters=sorted(set(''.join(map(chr,range(32,127)))+vietnamese+vietnamese.upper()+'·–'))
with (root/'Glyphs.h').open('w',encoding='utf-8') as out:
 def put(s):print(s,file=out)
 put('// Nunito Bold, SIL OFL 1.1. See Nunito-OFL.txt. Generated via tools/make_font.py.\n#pragma once\n#include <stdint.h>')
 put('struct Glyph { uint32_t offset; uint16_t id; uint8_t w,h,advance; int8_t left,top; };')
 put('struct Typeface { const Glyph *g; const uint8_t *data; int n, center; };')
 for size in (15,18,22,36,56):
  f=ImageFont.truetype(sys.argv[1],size)
  chars=characters if size<30 else sorted(set(' 0123456789:.+-/'))
  blob=[]; table=[]
  for ch in chars:
   mask,(left,top)=f.getmask2(ch,mode='L',anchor='ls')
   w,h=mask.size
   table.append((len(blob),ord(ch),w,h,round(f.getlength(ch)),left,top))
   op=[(int(v)+8)//17 for v in mask]+[0]
   blob.extend((op[i]<<4)|op[i+1] for i in range(0,w*h,2))
  put('constexpr Glyph glyph%d[]={'%size)
  for row in table: put('{'+','.join(map(str,row))+'},')
  put('};\nconstexpr uint8_t bits%d[]={'%size)
  for i in range(0,len(blob),40):put(','.join(map(str,blob[i:i+40]))+',')
  put('};\nconstexpr Typeface font%d={glyph%d,bits%d,%d,%d};'%(size,size,size,len(table),round(size*0.34)))
