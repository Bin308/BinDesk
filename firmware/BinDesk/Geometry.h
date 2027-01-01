#pragma once
#include <stdint.h>
namespace Bin {
// This panel's native column axis points down in the landscape enclosure.
// MX reverses native columns, i.e. landscape Y. Keep BGR and portrait addressing.
constexpr uint8_t displayMadctl = 0x40 | 0x08;
// Only saved four-point calibrations use the mirrored 1.0.0 coordinate system.
// Keep the old key intact in case the bootloader rolls back.
constexpr int axisMask(uint8_t current, uint8_t legacy){
  return current<4?current:(legacy<4?(legacy^1):0);
}
// Logical landscape. Native glass remains 320 x 480, top of portrait at left.
struct Point { int x,y; };
inline Point native(int x,int y,bool flip){return flip?Point{y,479-x}:Point{319-y,x};}
inline Point logical(int x,int y,bool flip){return flip?Point{479-y,x}:Point{y,319-x};}
inline bool inside(Point p,int x,int y,int w,int h){
  return p.x>=x && p.x<x+w && p.y>=y && p.y<y+h;
}
constexpr Point targets[]={{40,40},{439,40},{439,279},{40,279}};
// Detect independent axis inversions from four taps of known screen positions.
inline Point touch(int x,int y,bool flip,int mask){
  return logical(mask&1?319-x:x,mask&2?479-y:y,flip);
}
inline int detect(const Point raw[4],bool flip) {
  for(int mask=0;mask<4;mask++){
    bool ok=true;
    for(int i=0;i<4;i++){
      Point p=touch(raw[i].x,raw[i].y,flip,mask), t=targets[i];
      if(!inside(p,t.x-32,t.y-32,65,65))ok=false;
    }
    if(ok)return mask;
  }
  return -1;
}
}
