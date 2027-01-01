#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "Version.h"
namespace Package {
constexpr size_t headerSize=224, signedSize=143;
inline uint32_t le(const uint8_t *p){return p[0]|(p[1]<<8)|(p[2]<<16)|(uint32_t(p[3])<<24);}
struct Header {
  uint8_t h[headerSize]{};
  uint32_t release()const{return le(h+12);}
  uint32_t length()const{return le(h+16);}
  const uint8_t *digest()const{return h+20;}
  const uint8_t *key()const{return h+52;}
  bool valid(size_t total,size_t room)const{
    if(memcmp(h,"BINDESK-S3P1",12)||release()<BIN_RELEASE||release()>999999||
       length()<1024||length()>room||total!=length()+headerSize||h[143]<64||h[143]>72)return false;
    for(int i=144+h[143];i<224;i++)if(h[i])return false;
    return true;
  }
};
}
