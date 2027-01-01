#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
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
inline bool parsePart(const char *&p,uint32_t &out){
  if(*p<'0'||*p>'9')return false;
  uint32_t v=*p++-'0';
  if(*p>='0'&&*p<='9'){
    if(v==0)return false;
    v=v*10+uint32_t(*p++-'0');
  }
  if(*p>='0'&&*p<='9')return false;
  out=v;return true;
}
inline bool parseTag(const char *location,uint32_t &release,char *tag,size_t tagSize){
  if(!location)return false;
  const char *m=strstr(location,"/releases/tag/v");
  if(!m)return false;
  const char *p=m+15;
  uint32_t a=0,b=0,c=0;
  if(!parsePart(p,a)||*p++!='.'||!parsePart(p,b)||*p++!='.'||!parsePart(p,c))return false;
  if(*p&&*p!='?'&&*p!='#'&&*p!='/')return false;
  release=a*10000u+b*100u+c;
  if(tag&&tagSize)snprintf(tag,tagSize,"v%u.%u.%u",unsigned(a),unsigned(b),unsigned(c));
  return true;
}
inline bool validAssetUrl(const char *url){
  if(!url||strncmp(url,"https://",8)!=0)return false;
  size_t len=strlen(url);
  if(len>=1500)return false;
  for(size_t i=0;i<len;i++){
    unsigned char ch=uint8_t(url[i]);
    if(ch<=32||ch>=127)return false;
  }
  const char *host=url+8;
  const char *slash=strchr(host,'/');
  if(!slash||slash==host||host[0]=='.'||slash[-1]=='.')return false;
  for(const char *p=host;p<slash;p++){
    unsigned char ch=uint8_t(*p);
    bool ok=(ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='-'||ch=='.';
    if(!ok)return false;
  }
  size_t hlen=size_t(slash-host);
  constexpr char gh[]="github.com",cdn[]=".githubusercontent.com";
  constexpr size_t gLen=sizeof(gh)-1,cLen=sizeof(cdn)-1;
  return (hlen==gLen&&memcmp(host,gh,gLen)==0)||(hlen>cLen&&memcmp(slash-cLen,cdn,cLen)==0);
}
}
