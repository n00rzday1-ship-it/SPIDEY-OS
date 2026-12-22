// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <math.h>
#include "ride.h"
constexpr unsigned GNSS_CAP=64;
constexpr uint32_t GNSS_STALE_MS=10000;
struct Satellite{uint16_t svid;uint8_t constellation;bool used;float azimuth,elevation,cn0,frequencyMHz;};
inline bool validSatellite(int constellation,int id,double az,double el,double cn,double mhz){
 return constellation>=0&&constellation<=7&&id>0&&id<=999&&isfinite(az)&&az>=0&&az<=360&&isfinite(el)&&el>=0&&el<=90&&isfinite(cn)&&cn>=0&&cn<=100&&isfinite(mhz)&&mhz>=0&&mhz<=10000;
}
inline const char* constellationName(uint8_t c){
 const char* const names[]={"Unknown","GPS","SBAS","GLONASS","QZSS","BeiDou","Galileo","NavIC"};
 return c<=7?names[c]:names[0];
}
inline char constellationCode(uint8_t c){switch(c){case 1:return 'G';case 2:return 'S';case 3:return 'R';case 4:return 'J';case 5:return 'C';case 6:return 'E';case 7:return 'I';default:return '?';}}
inline bool sameSatellite(const Satellite& a,const Satellite& b){return a.constellation==b.constellation&&a.svid==b.svid;}
inline bool strongerSatellite(const Satellite& a,const Satellite& b){return a.used!=b.used?a.used:a.cn0>b.cn0;}
inline void skyXY(const Satellite& s,int cx,int cy,int radius,int& x,int& y){
 double a=s.azimuth*0.017453292519943295,r=radius*(90.0-s.elevation)/90.0;
 x=cx+int(lround(r*sin(a)));y=cy-int(lround(r*cos(a)));
}
struct SkySnapshot{
 Satellite rows[GNSS_CAP];unsigned count=0,total=0,used=0;
 uint32_t received=0;bool valid=false;uint64_t stamp=0;
 void clear(){count=total=used=0;valid=false;stamp=0;}
 bool fresh(uint32_t now)const{return freshFix(valid,now,received,GNSS_STALE_MS);}
};
