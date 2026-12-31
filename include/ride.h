// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <math.h>
#include <stdint.h>

inline double distanceM(double lat1,double lon1,double lat2,double lon2) {
  const double r=0.017453292519943295;
  double dlat=(lat2-lat1)*r,dlon=(lon2-lon1)*r;
  double h=sin(dlat/2)*sin(dlat/2)+cos(lat1*r)*cos(lat2*r)*sin(dlon/2)*sin(dlon/2);
  h=fmax(0.0,fmin(1.0,h));
  return 6371000.0*2*atan2(sqrt(h),sqrt(1-h));
}
inline bool validPosition(double lat,double lon,double accuracy,double maxAccuracy) {
  return isfinite(lat)&&isfinite(lon)&&isfinite(accuracy)&&lat>=-90&&lat<=90&&lon>=-180&&lon<=180&&accuracy>=0&&accuracy<=maxAccuracy;
}
inline bool freshFix(bool valid,uint32_t now,uint32_t received,uint32_t maxAge) {
  return valid && uint32_t(now-received)<maxAge;
}
inline bool plausibleStep(double metres,double seconds,double minStep) {
  return seconds>0&&seconds<=15&&metres>=minStep&&metres<=fmin(150.0,45.0*seconds);
}

// Keep the position anchor and the current sample on the same clock.
// Phone timestamps are monotonic. Use wrap-safe device time for legacy senders.
inline double anchorSeconds(bool continuous, uint64_t stamp, uint64_t anchorStamp,
                            uint32_t sample, uint32_t anchorSample) {
  if(!continuous) return 0;
  if(stamp || anchorStamp) {
    if(!anchorStamp || stamp <= anchorStamp) return 0;
    return double(stamp-anchorStamp)/1000.0;
  }
  return double(uint32_t(sample-anchorSample))/1000.0;
}

// GPS-reported speed is preferable to differencing noisy coordinates.
struct SpeedEstimate { float metresPerSecond; bool valid; bool reported; };
inline SpeedEstimate estimateSpeed(float reported,float uncertainty,double deltaM,double seconds,double accuracy) {
  if(isfinite(reported)&&reported>=0&&reported<=35&&(!isfinite(uncertainty)||(uncertainty>=0&&uncertainty<=2.5f)))
    return {reported<0.35f?0.0f:reported,true,true};
  if(seconds>=2&&seconds<=10&&deltaM>=fmax(3.0,accuracy*0.7)&&deltaM/seconds<=35)
    return {float(deltaM/seconds),true,false};
  return {0,false,false};
}
inline float smoothSpeed(float previous,float measured,double seconds,bool previousValid) {
  if(!previousValid||seconds<=0||seconds>8||measured==0)return measured;
  double alpha=1-exp(-seconds/0.9);
  return previous+float(alpha)*(measured-previous);
}
inline bool newFixStamp(uint64_t previous,uint64_t next,bool sameSession){return !sameSession||next>previous;}
