#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <initializer_list>
#include "Geometry.h"

// LCDWIKI ES3C40P only. The LCD shares EN with the S3.
// https://www.lcdwiki.com/4.0inch_ESP32-S3_Display
namespace Panel {
constexpr int CS_PIN=10, DC_PIN=46, BL_PIN=45, TP_RST=18, TP_INT=17;
constexpr uint8_t TOUCH=0x38;
constexpr int WIDTH=320, HEIGHT=480;
constexpr uint32_t BUS_HZ=40000000;
bool pwm=false,sleeping=false;
void brightness(int percent) {
  if (pwm) ledcWrite(BL_PIN, (percent*255+50)/100);
  else digitalWrite(BL_PIN,percent?HIGH:LOW);
}
void command(uint8_t reg, std::initializer_list<uint8_t> bytes={}) {
  digitalWrite(DC_PIN,LOW);
  SPI.write(reg);
  digitalWrite(DC_PIN,HIGH);
  for(uint8_t b:bytes) SPI.write(b);
}
void startWrite() {
  SPI.beginTransaction(SPISettings(BUS_HZ,MSBFIRST,SPI_MODE0));
  digitalWrite(CS_PIN,LOW);
}
void finishWrite() {
  digitalWrite(CS_PIN,HIGH);
  SPI.endTransaction();
}
void initDisplay() {
  pinMode(1,OUTPUT); digitalWrite(1,HIGH);  // keep the audio amplifier muted
  pinMode(BL_PIN,OUTPUT); digitalWrite(BL_PIN,LOW);
  pwm=ledcAttach(BL_PIN,5000,8);
  brightness(0);
  pinMode(CS_PIN,OUTPUT); digitalWrite(CS_PIN,HIGH);
  pinMode(DC_PIN,OUTPUT); digitalWrite(DC_PIN,HIGH);
  SPI.begin(12,13,11,-1);
  delay(50);
  startWrite(); command(0x01); finishWrite(); delay(150);
  // ST7796S, tuned for this IPS glass. Register values from LCDWIKI ST7796_Init.txt.
  startWrite();
  command(0xF0,{0xC3}); command(0xF0,{0x96});
  command(0x36,{Bin::displayMadctl}); command(0x3A,{0x05});
  command(0xB0,{0x80}); command(0xB6,{0,2}); command(0xB5,{2,3,0,4});
  // 0xB4=0x01 selects 1-dot inversion to avoid DC-bias image retention on this IPS glass.
  command(0xB1,{0x80,0x10}); command(0xB4,{0x01}); command(0xB7,{0xC6});
  command(0xC5,{0x1C}); command(0xE4,{0x31});
  command(0xE8,{0x40,0x8A,0,0,0x29,0x19,0xA5,0x33}); command(0xC2,{0xA7});
  command(0xE0,{240,9,19,18,18,43,60,68,75,27,24,23,29,33});
  command(0xE1,{240,9,19,12,13,39,59,68,77,11,23,23,29,33});
  command(0x21); command(0xF0,{0x3C}); command(0xF0,{0x69});
  command(0x13); command(0x11); finishWrite(); delay(150);
  startWrite(); command(0x36,{Bin::displayMadctl}); command(0x29); finishWrite();
  sleeping=false;
  delay(25);
}
// Put the panel into ST7796S Sleep-In (stops driving glass) or wake it back up.
void sleep(bool on) {
  if (sleeping==on) return;
  if (on) {
    brightness(0);
    startWrite(); command(0x28); command(0x10); finishWrite();
    sleeping=true;
  } else {
    startWrite(); command(0x11); finishWrite();
    delay(120);
    startWrite(); command(0x29); finishWrite();
    sleeping=false;
  }
}
bool initTouch() {
  pinMode(TP_INT,INPUT_PULLUP);
  pinMode(TP_RST,OUTPUT); digitalWrite(TP_RST,LOW); delay(15);
  digitalWrite(TP_RST,HIGH); delay(220);
  if (!Wire.begin(16,15,400000)) return false;
  Wire.setTimeOut(18);
  Wire.beginTransmission(TOUCH);
  return Wire.endTransmission()==0;
}
// -1 = transient I2C error or multi-touch, 0 = released, 1 = one finger
int sample(int &x,int &y) {
  Wire.beginTransmission(TOUCH); Wire.write(0x02);
  if(Wire.endTransmission(false)!=0 || Wire.requestFrom(TOUCH,size_t(5))!=5) return -1;
  uint8_t r[5]; for(auto &b:r) b=Wire.read();
  if((r[0]&15)==0) return 0;
  if((r[0]&15)!=1) return -1;
  x=((r[1]&15)<<8)|r[2]; y=((r[3]&15)<<8)|r[4];
  return (x<WIDTH && y<HEIGHT) ? 1 : -1;
}
}
namespace Panel {
// Stream the rotated RGB565 buffer in 8-line native stripes. This keeps the
// controller's vendor portrait preset and avoids depending on MV scan direction.
void show(const uint16_t *pixels,bool flip,int left=0,int right=479){
  static uint16_t stripe[8*WIDTH];
  int top=flip?479-right:left, last=flip?479-left:right;
  startWrite();
  command(0x2A,{0,0,1,63});
  command(0x2B,{uint8_t(top>>8),uint8_t(top),uint8_t(last>>8),uint8_t(last)});
  command(0x2C);
  for(int y=top;y<=last;y+=8){
    int n=last-y+1;if(n>8)n=8;
    for(int x=0;x<WIDTH;x++){
      auto p=Bin::logical(x,y,flip);
      const uint16_t *s=pixels+p.y*480+p.x;
      for(int i=0;i<n;i++)stripe[i*WIDTH+x]=s[flip?-i:i];
    }
    SPI.writePixels(stripe,n*WIDTH*2);
  }
  finishWrite();
}
// Full-screen AC cycling pattern to clear IPS image retention (de-ghosting).
void washFrame(int step){
  static uint16_t stripe[8*WIDTH];
  const uint16_t solid[]={0xffff,0x0000,0x8410,0xf800,0x07e0,0x001f};
  int mode=step%8;
  startWrite();
  command(0x2A,{0,0,1,63});
  command(0x2B,{0,0,1,223});
  command(0x2C);
  if(mode<6){
    uint16_t c=solid[mode];
    for(int i=0;i<8*WIDTH;i++)stripe[i]=c;
    for(int y=0;y<HEIGHT;y+=8)SPI.writePixels(stripe,8*WIDTH*2);
  }else{
    bool inv=mode==7;
    for(int y=0;y<HEIGHT;y+=8){
      for(int i=0;i<8;i++){
        bool ry=((y+i)&2)!=0;
        for(int x=0;x<WIDTH;x++)stripe[i*WIDTH+x]=((ry^((x&2)!=0))^inv)?0xffff:0x0000;
      }
      SPI.writePixels(stripe,8*WIDTH*2);
    }
  }
  finishWrite();
}
}
