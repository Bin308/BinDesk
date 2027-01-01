#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <initializer_list>
#include <math.h>
#include "Glyphs.h"

namespace Bin {
using Color=uint16_t;
constexpr Color rgb(int r,int g,int b) {return ((r&248)<<8)|((g&252)<<3)|(b>>3);}
constexpr Color hex(unsigned v) {return rgb(v>>16,(v>>8)&255,v&255);}
constexpr int smaller(int x,int y){return x<y?x:y;}
constexpr int larger(int x,int y){return x>y?x:y;}
constexpr int clampInt(int x,int lo,int hi){return larger(lo,smaller(hi,x));}
constexpr Color white=0xFFFF, ink=hex(0x272744), gray=hex(0x63617A),
               accent=hex(0x6147B9),bg=hex(0xF7F5FE),coral=hex(0xFF8067),
               lilac=hex(0xE7DFFF),mint=hex(0xB8EFE2),peach=hex(0xFFD7BB),
               yellow=hex(0xFFE5A1), teal=hex(0x147461);
inline Color mix(Color a,Color b,int k,int total) {
  int t=total-k;
  return ((((a>>11)*t+(b>>11)*k)/total)<<11) |
      (((((a>>5)&63)*t+((b>>5)&63)*k)/total)<<5) | (((a&31)*t+(b&31)*k)/total);
}
inline uint16_t nextCode(const char *&p) {
  unsigned a=uint8_t(*p++);
  if(a<128) return a;
  if(a<192 || !*p) return '?';
  unsigned b=uint8_t(*p++)&63;
  if(a<224) return ((a&31)<<6)|b;
  if(a<240 && *p) return ((a&15)<<12)|(b<<6)|(uint8_t(*p++)&63);
  return '?';
}
inline const Glyph &glyph(const Typeface &f,uint16_t id) {
  int l=0, r=f.n-1;
  while(l<=r){ int i=(l+r)/2; if(f.g[i].id==id)return f.g[i];
    if(f.g[i].id<id) l=i+1; else r=i-1; }
  return f.g[0];
}
inline int textWidth(const char *s,const Typeface &font) {
  int w=0; while(*s) w+=glyph(font,nextCode(s)).advance; return w;
}
struct Canvas {
  static constexpr int W=480,H=320;
  Color *buf=nullptr;
  void span(int x,int y,int n,Color c) {
    if(unsigned(y)>=H || x>=W || x+n<=0 || n<=0)return;
    int x2=smaller(x+n,W);
    for(int i=larger(0,x); i<x2; ++i) buf[y*W+i]=c;
  }
  void rect(int x,int y,int w,int h,Color c) {for(int i=y;i<y+h;++i)span(x,i,w,c);}
  void box(int x,int y,int w,int h,int r,Color c) {
    r=smaller(r,smaller(w,h)/2);
    for(int j=0;j<h;j++){
      int d=larger(0,r-smaller(j,h-1-j)-1);
      int inset=d?r-int(sqrtf(float(r*r-d*d))+0.4f):0;
      span(x+inset,y+j,w-2*inset,c);
    }
  }
  void dot(int x,int y,int radius,Color c) {
    for(int d=-radius;d<=radius;d++){
      int n=int(sqrtf(float(radius*radius-d*d))+0.35f);
      span(x-n,y+d,n*2+1,c);
    }
  }
  void line(int x,int y,int u,int v,Color c,int r=1) {
    int dx=u-x,dy=v-y,n=larger(abs(dx),abs(dy));
    if(!n){dot(x,y,r,c);return;}
    for(int j=0;j<=n;j++)dot(x+dx*j/n,y+dy*j/n,r,c);
  }
  void label(int x,int y,const char *s,const Typeface &f=font18,Color c=ink,int align=0) {
    if(align==0)x-=textWidth(s,f)/2;
    if(align>0)x-=textWidth(s,f);
    while(*s) {
      const auto &g=glyph(f,nextCode(s));
      const auto *a=f.data+g.offset;
      for(int j=0;j<g.h;j++){
        int yy=y+f.center+g.top+j;
        if(unsigned(yy)>=H)continue;
        for(int i=0;i<g.w;i++){
          int xx=x+g.left+i;
          if(unsigned(xx)>=W)continue;
          int pos=j*g.w+i;
          int k=pos%2 ? a[pos/2]&15 : a[pos/2]>>4;
          if(k) {auto &v=buf[yy*W+xx]; v=k==15?c:mix(v,c,k,15);}
        }
      }
      x+=g.advance;
    }
  }
  void key(int x,int y,int w,int h,const char *s,Color fill=accent,Color fg=white,const Typeface &f=font18){
    box(x,y,w,h,15,fill);label(x+w/2,y+h/2,s,f,fg);
  }
};
}
