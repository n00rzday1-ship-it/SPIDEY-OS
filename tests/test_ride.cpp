#include <cassert>
#include "../include/ride.h"
#include "../include/survey.h"
#include "../include/input.h"
#include "../include/gnss.h"
int main() {
 assert(boundedBody(1024,1024)&&!boundedBody(1025,1024)&&!boundedBody(0,1024));
 assert(knownAction("timer_reset")&&!knownAction("lab_mode")&&!knownAction("unknown"));
 assert(validFixInput(12,77,4,8000,100)&&!validFixInput(12,77,4,8001,100));
 assert(validSatellite(1,12,90,45,38,1575.42));
 assert(!validSatellite(8,1,0,0,20,0)&&!validSatellite(1,0,0,0,20,0));
 assert(!validSatellite(1,1,361,0,20,0)&&!validSatellite(1,1,0,91,20,0)&&!validSatellite(1,1,NAN,0,20,0));
 Satellite a={12,1,true,0,0,38,1575.42f},b={12,6,false,90,45,50,0};
 int x,y;skyXY(a,100,100,60,x,y);assert(x==100&&y==40);
 skyXY(b,100,100,60,x,y);assert(x==130&&y==100);
 a.elevation=90;skyXY(a,100,100,60,x,y);assert(x==100&&y==100);
 assert(!sameSatellite(a,b)&&strongerSatellite(a,b));
 SkySnapshot sky;sky.valid=true;sky.received=100;assert(sky.fresh(10099)&&!sky.fresh(10100));sky.clear();assert(!sky.fresh(100));
 assert(SURVEY_CAP==120&&SURVEY_DETAIL_CAP==240);
 assert(sizeof(RadioObservation)<=48);
 // Latency must not inflate speed. Six seconds without fixes breaks continuity.
 assert(anchorSeconds(true,4400,1400,6000,5000)==3);
 assert(anchorSeconds(false,7400,1400,7000,1000)==0);
 assert(anchorSeconds(true,1400,1400,6000,5000)==0);
 assert(anchorSeconds(true,1200,1400,6000,5000)==0);
 assert(anchorSeconds(true,1400,0,6000,5000)==0);
 assert(anchorSeconds(true,0,0,20,0xfffffff0U)==0.036);
 assert(!estimateSpeed(-1,NAN,50,anchorSeconds(false,7400,1400,7000,1000),3).valid);
 assert(estimateSpeed(4,0.3f,50,0,3).reported);
 auto zero=estimateSpeed(0.2f,0.4f,0,1,5);assert(zero.valid&&zero.reported&&zero.metresPerSecond==0);
 auto slow=estimateSpeed(1.2f,0.2f,0,1,4);assert(slow.valid&&slow.metresPerSecond>1.1f);
 auto fast=estimateSpeed(8.5f,0.3f,2,1,4);assert(fast.valid&&fast.metresPerSecond==8.5f);
 assert(!estimateSpeed(55,1,2,1,4).valid);
 assert(!estimateSpeed(1,8,2,2,8).valid);
 assert(!estimateSpeed(-1,NAN,2,3,10).valid);
 auto derived=estimateSpeed(-1,NAN,15,3,4);assert(derived.valid&&!derived.reported&&derived.metresPerSecond==5);
 assert(smoothSpeed(10,0,1,true)==0);
 assert(smoothSpeed(0,10,1,true)>6&&smoothSpeed(0,10,1,true)<8);
 assert(smoothSpeed(10,2,20,true)==2);
 assert(!newFixStamp(100,100,true)&&!newFixStamp(100,90,true));
 assert(newFixStamp(100,101,true)&&newFixStamp(100,90,false));
 assert(boundedRssi(-200)==-127);
 assert(boundedRssi(-42)==-42);
 assert(boundedRssi(12)==0);
 assert(distanceM(0,0,0,0)==0);
 assert(fabs(distanceM(0,0,0,1)-111194.9266)<1);
 assert(distanceM(0,179.9,0,-179.9)<23000);
 assert(validPosition(0,0,5,35));
 assert(validPosition(-90,180,35,35));
 assert(!validPosition(91,0,5,35));
 assert(!validPosition(0,181,5,35));
 assert(!validPosition(0,0,-1,35));
 assert(!validPosition(0,0,36,35));
 assert(!validPosition(NAN,0,5,35));
 assert(!validPosition(0,INFINITY,5,35));
 assert(freshFix(true,300,100,3500));
 assert(!freshFix(true,3600,100,3500));
 assert(!freshFix(false,300,100,3500));
 assert(freshFix(true,20,0xfffffff0U,3500));
 assert(plausibleStep(8,1,2));
 assert(!plausibleStep(1,1,2));
 assert(!plausibleStep(46,1,2));
 assert(!plausibleStep(20,20,2));
 assert(!plausibleStep(20,0,2));
}
