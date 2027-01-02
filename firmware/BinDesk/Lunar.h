#pragma once
// Vietnamese Lunar Calendar (Am lich Viet Nam, UTC+7).
// Based on astronomical New Moon and Sun longitude calculations (Jean Meeus / Ho Ngoc Duc).
// Pure C++ without Arduino dependencies so it is unit-tested on desktop.
#include <math.h>
#include <stdio.h>
namespace Bin {
struct LunarDate {
  int day=1,month=1,year=2025;
  bool leap=false;
};
namespace Lunar {
constexpr double kPi=3.14159265358979323846;
inline int jdFromDate(int dd,int mm,int yy){
  int a=(14-mm)/12;
  int y=yy+4800-a;
  int m=mm+12*a-3;
  int jd=dd+(153*m+2)/5+365*y+y/4-y/100+y/400-32045;
  if(jd<2299161)jd=dd+(153*m+2)/5+365*y+y/4-32083;
  return jd;
}
inline double newMoon(int k){
  double T=k/1236.85,T2=T*T,T3=T2*T,dr=kPi/180.0;
  double Jd1=2415020.75933+29.53058868*k+0.0001178*T2-0.000000155*T3;
  Jd1+=0.00033*sin((166.56+132.87*T-0.009173*T2)*dr);
  double M=359.2242+29.10535608*k-0.0000333*T2-0.00000347*T3;
  double Mpr=306.0253+385.81691806*k+0.0107306*T2+0.00001236*T3;
  double F=21.2964+390.67050646*k-0.0016528*T2-0.00000239*T3;
  double C1=(0.1734-0.000393*T)*sin(M*dr)+0.0021*sin(2*dr*M)
           -0.4068*sin(Mpr*dr)+0.0161*sin(dr*2*Mpr)-0.0004*sin(dr*3*Mpr)
           +0.0104*sin(dr*2*F)-0.0051*sin(dr*(M+Mpr))-0.0074*sin(dr*(M-Mpr))
           +0.0004*sin(dr*(2*F+M))-0.0004*sin(dr*(2*F-M))-0.0006*sin(dr*(2*F+Mpr))
           +0.0010*sin(dr*(2*F-Mpr))+0.0005*sin(dr*(2*Mpr+M));
  double dt=T<-11?0.001+0.000839*T+0.0002261*T2-0.00000845*T3-0.000000081*T*T3
                 :-0.000278+0.000265*T+0.000262*T2;
  return Jd1+C1-dt;
}
inline int newMoonDay(int k,double tz){return int(floor(newMoon(k)+0.5+tz/24.0));}
inline int sunLongitude(int jdn,double tz){
  double T=(jdn-0.5-tz/24.0-2451545.0)/36525.0,T2=T*T,dr=kPi/180.0;
  double M=357.52910+35999.05030*T-0.0001559*T2-0.00000048*T*T2;
  double L0=280.46645+36000.76983*T+0.0003032*T2;
  double DL=(1.914600-0.004817*T-0.000014*T2)*sin(dr*M)
           +(0.019993-0.000101*T)*sin(dr*2*M)+0.000290*sin(dr*3*M);
  double L=(L0+DL)*dr;
  L-=kPi*2*floor(L/(kPi*2));
  return int(floor(L/kPi*6.0));
}
inline int month11(int yy,double tz){
  int off=jdFromDate(31,12,yy)-2415021;
  int k=int(floor(off/29.530588853));
  int nm=newMoonDay(k,tz);
  if(sunLongitude(nm,tz)>=9)nm=newMoonDay(k-1,tz);
  return nm;
}
inline int leapOffset(int a11,double tz){
  int k=int(floor((a11-2415021.076998695)/29.530588853+0.5));
  int last=0,i=1,arc=sunLongitude(newMoonDay(k+i,tz),tz);
  do{
    last=arc;i++;
    arc=sunLongitude(newMoonDay(k+i,tz),tz);
  }while(arc!=last&&i<14);
  return i-1;
}
inline LunarDate convert(int dd,int mm,int yy,double tz=7.0){
  int dayNum=jdFromDate(dd,mm,yy);
  int k=int(floor((dayNum-2415021.076998695)/29.530588853));
  // The mean lunation estimate can be one cycle early or late.
  while(newMoonDay(k,tz)>dayNum)--k;
  while(newMoonDay(k+1,tz)<=dayNum)++k;
  int start=newMoonDay(k,tz);
  int a11=month11(yy,tz),b11=a11,lunarYear=yy;
  if(a11>=start){a11=month11(yy-1,tz);}
  else{lunarYear=yy+1;b11=month11(yy+1,tz);}
  int lunarDay=dayNum-start+1;
  int diff=int(floor((start-a11)/29.0));
  bool leap=false;
  int lunarMonth=diff+11;
  if(b11-a11>365){
    int off=leapOffset(a11,tz);
    if(diff>=off){
      lunarMonth=diff+10;
      if(diff==off)leap=true;
    }
  }
  if(lunarMonth>12)lunarMonth-=12;
  if(lunarMonth>=11&&diff<4)lunarYear-=1;
  return {lunarDay,lunarMonth,lunarYear,leap};
}
inline void canChiYear(int lunarYear,char *out,size_t n){
  static const char *can[]={"Canh","Tân","Nhâm","Quý","Giáp","Ất","Bính","Đinh","Mậu","Kỷ"};
  static const char *chi[]={"Thân","Dậu","Tuất","Hợi","Tý","Sửu","Dần","Mão","Thìn","Tỵ","Ngọ","Mùi"};
  int c=(lunarYear%10+10)%10,z=(lunarYear%12+12)%12;
  snprintf(out,n,"%s %s",can[c],chi[z]);
}
inline void formatShort(const LunarDate &d,char *out,size_t n){
  char cc[20];canChiYear(d.year,cc,sizeof cc);
  snprintf(out,n,"Âm lịch: %d/%d%s · %s",d.day,d.month,d.leap?" nhuận":"",cc);
}
}
}
