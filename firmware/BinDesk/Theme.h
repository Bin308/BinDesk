#pragma once
// Curated IPS-friendly color themes and home layouts for Bin Desk.
// Pure C++ without Arduino dependencies.
#include "Canvas.h"
namespace Bin {
struct Palette {
  const char *name;
  Color skyTop, skyBot, ridge[3];
  Color panel, lightPanel, accent, glow, glint, blush, sub, muted, deep, mouthDark, text, sun;
};
constexpr int themeCount=5;
constexpr Palette themes[themeCount]={
  // 0: Dem tim (classic Bin)
  {"Đêm tím", hex(0x0c1025), hex(0x28264a), {hex(0x49457a), hex(0x34335e), hex(0x191c39)},
   hex(0x292d4f), hex(0x3c4066), hex(0x82f5d8), hex(0x226564), hex(0xdffff4),
   hex(0xfc99b7), hex(0xcecff8), hex(0xa1acd9), hex(0x0f2531), hex(0x1a1e38), hex(0xdde6ff), hex(0xffda6b)},
  // 1: Bien sau (ocean cyan)
  {"Biển sâu", hex(0x081a24), hex(0x14384a), {hex(0x225a70), hex(0x164254), hex(0x0d2936)},
   hex(0x153445), hex(0x234c61), hex(0x6ef2ff), hex(0x1a6875), hex(0xdffbff),
   hex(0xff9ec2), hex(0xb5e3f5), hex(0x7fb4c9), hex(0x08212b), hex(0x0d222e), hex(0xddf4ff), hex(0xffe07d)},
  // 2: Rung thong (matcha forest)
  {"Rừng thông", hex(0x0b1c17), hex(0x1b3a2e), {hex(0x31614c), hex(0x224737), hex(0x132b21)},
   hex(0x1a362b), hex(0x294f40), hex(0x9ef09a), hex(0x2a6633), hex(0xe6ffe5),
   hex(0xffa69e), hex(0xc5ebd0), hex(0x8fb89d), hex(0x0c2418), hex(0x11241c), hex(0xe2f7e8), hex(0xffe484)},
  // 3: Hoang hon (warm sunset)
  {"Hoàng hôn", hex(0x1f1224), hex(0x452236), {hex(0x70394d), hex(0x52273a), hex(0x2e1726)},
   hex(0x3b2236), hex(0x54334d), hex(0xffbe76), hex(0x7d4c24), hex(0xfff0d9),
   hex(0xff7fa3), hex(0xf5c8d8), hex(0xc996ab), hex(0x2b141c), hex(0x261421), hex(0xffeae0), hex(0xffe082)},
  // 4: Toi gian (carbon minimal)
  {"Tối giản", hex(0x111318), hex(0x1d212b), {hex(0x2e3442), hex(0x232833), hex(0x171a21)},
   hex(0x222630), hex(0x343a47), hex(0x90d5ff), hex(0x264d66), hex(0xe6f5ff),
   hex(0xf79bb4), hex(0xc6cfde), hex(0x8c96a8), hex(0x101824), hex(0x161920), hex(0xe0e5f0), hex(0xffdc7a)}
};
constexpr int styleCount=3;
constexpr const char *styleNames[styleCount]={"Cân bằng","Đồng hồ lớn","Tối giản"};
inline const Palette &palette(int index){
  return themes[(index>=0&&index<themeCount)?index:0];
}
struct DevicePrefs {
  uint8_t version=1;
  uint8_t volume=70;    // 0..100
  uint8_t theme=0;      // 0..themeCount-1
  uint8_t homeStyle=0;  // 0..styleCount-1
};
inline void clampDevice(DevicePrefs &d){
  d.version=1;
  if(d.volume>100)d.volume=70;
  if(d.theme>=themeCount)d.theme=0;
  if(d.homeStyle>=styleCount)d.homeStyle=0;
}
}
