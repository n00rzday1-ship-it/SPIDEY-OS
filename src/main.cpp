// SPDX-License-Identifier: GPL-3.0-or-later
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <SD.h>
#include <LittleFS.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include "config.h"
#include "touch_soft.h"
#include "ride.h"
#include "survey.h"
#include "companion_html.h"

TFT_eSPI tft;
TFT_eSprite frame(&tft);
TouchSoft touch;
WebServer http(80);
Preferences prefs;

struct Theme { const char* name; uint16_t bg,panel,line,accent,muted,text; };
constexpr uint16_t rgb(uint8_t r,uint8_t g,uint8_t b) {return ((r&248)<<8)|((g&252)<<3)|(b>>3);}
const Theme themes[]={
 {"CRIMSON",rgb(10,13,19),rgb(23,29,41),rgb(44,53,70),rgb(255,61,82),rgb(147,162,181),rgb(240,245,253)},
 {"GLACIER",rgb(5,17,27),rgb(17,40,57),rgb(35,67,89),rgb(62,217,245),rgb(159,191,207),rgb(237,249,255)},
 {"VOLT",rgb(12,20,15),rgb(25,43,33),rgb(51,72,60),rgb(160,247,81),rgb(168,189,173),rgb(241,255,240)},
 {"VIOLET",rgb(19,12,28),rgb(38,26,56),rgb(62,45,84),rgb(191,137,255),rgb(189,171,211),rgb(252,243,255)}
};
const uint16_t GOOD=rgb(61,220,153),WARN=rgb(255,186,72);
uint8_t themeIndex=0;
const Theme& th(){return themes[themeIndex];}
bool miles=false,animations=true,sdReady=false,fsReady=false,apReady=false,bleReady=false,spriteReady=false,preferencesReady=false;
enum Screen{HOME,SPEED,TIMER,MAP,SCANNER,SETTINGS,ABOUT,CONFIRM};
Screen screen=HOME;
bool dirty=true,pressed=false,rebootPending=false,confirmReset=false;
uint32_t rebootAt=0,lastRender=0;

struct Fix{double lat=0,lon=0,alt=0;float speed=0,accuracy=999;uint32_t received=0;bool valid=false;}gps;
struct TrackPoint{double lat,lon;};
constexpr int TRACK_CAP=180;
TrackPoint route[TRACK_CAP]; int routeStart=0,routeCount=0;
double tripKm=0,maxKmh=0,prevLat=0,prevLon=0,trackLat=0,trackLon=0;
uint32_t tripStart=0,prevFix=0,trackFix=0;
bool havePrev=false,haveTrack=false;
uint32_t phoneAt=0;bool phoneSeen=false,phoneInternet=false,internetKnown=false,phoneGpsOn=false;
String providerState="waiting";
uint32_t swStart=0,swElapsed=0,timerDuration=5*60000UL,lapMs=0;
bool swRunning=false,countdown=false,timerDone=false;
uint16_t laps=0;
struct Network{String name,address;int rssi;};
constexpr int SCAN_CAP=18;
Network networks[SCAN_CAP];
int netCount=0,scanPage=0;
enum ScanState{IDLE,WIFI_SCAN,BLE_SCAN,SCAN_COMPLETE,SCAN_FAILED};
ScanState scanState=IDLE;
bool scanIsBle=false; String scanNote="Tap a scan button";
bool surveyActive=false,surveyInFlight=false,surveyNextBle=false;uint32_t surveyStarted=0,surveyNextAt=0,scanStarted=0;unsigned surveyCount=0;
SurveySample surveySamples[SURVEY_CAP];
bool phoneOnline(){return freshFix(phoneSeen,millis(),phoneAt,PHONE_STALE_MS);}
const char* gpsState(){
 if(freshFix(gps.valid,millis(),gps.received,GPS_STALE_MS)) return gps.accuracy<=GPS_RIDE_ACCURACY_M?"live":"low_accuracy";
 if(!WiFi.softAPgetStationNum())return "phone_disconnected";
 if(!phoneOnline())return "bridge_offline";
 if(!phoneGpsOn)return "gps_off";
 if(gps.valid)return "stale";
 return "waiting";
}
void markPhone(){phoneSeen=true;phoneAt=millis();dirty=true;}


bool live(){return freshFix(gps.valid,millis(),gps.received,GPS_STALE_MS)&&gps.accuracy<=GPS_RIDE_ACCURACY_M;}
float speedKmh(){return live()?gps.speed*3.6f:0;}
double avgKmh(){uint32_t age=millis()-tripStart;return age>1000?tripKm/(age/3600000.0):0;}
double units(double k){return miles?k*0.621371:k;}
const char* speedUnit(){return miles?"MPH":"KM/H";}
const char* distUnit(){return miles?"MI":"KM";}
String hms(uint32_t ms){uint32_t s=ms/1000;char b[16];snprintf(b,sizeof b,"%02lu:%02lu:%02lu",(unsigned long)(s/3600),(unsigned long)((s/60)%60),(unsigned long)(s%60));return String(b);}
String trimText(String s,unsigned n){if(s.length()>n)return s.substring(0,n-1)+"~";return s;}
TrackPoint pointAt(int i){return route[(routeStart+i)%TRACK_CAP];}
void appendPoint(double lat,double lon){if(routeCount<TRACK_CAP){route[(routeStart+routeCount)%TRACK_CAP]={lat,lon};routeCount++;}else{route[routeStart]={lat,lon};routeStart=(routeStart+1)%TRACK_CAP;}}
void resetTrip(){tripKm=maxKmh=0;routeCount=routeStart=0;havePrev=haveTrack=false;tripStart=millis();dirty=true;}
uint32_t elapsed(){return swElapsed+(swRunning?millis()-swStart:0);}
uint32_t timerValue(){uint32_t e=elapsed();return countdown?(e>=timerDuration?0:timerDuration-e):e;}
void resetTimer(){swRunning=false;swElapsed=0;timerDone=false;laps=0;lapMs=0;dirty=true;}
void timerToggle(){if(swRunning){swElapsed=elapsed();swRunning=false;}else{if(timerDone)resetTimer();swStart=millis();swRunning=true;}dirty=true;}
void saveSettings(){if(preferencesReady){prefs.putUChar("theme",themeIndex);prefs.putBool("miles",miles);prefs.putBool("motion",animations);}dirty=true;}
void ensureLog(){
 if(!sdReady||SD.exists("/tracks.csv"))return;
 File f=SD.open("/tracks.csv",FILE_WRITE);if(f){f.println("ms,lat,lon,speed_kmh,accuracy_m");f.close();}
}
bool acceptFix(JsonDocument& d){
 if(!d["lat"].is<double>()||!d["lon"].is<double>()||!d["accuracy"].is<double>())return false;
 double lat=d["lat"].as<double>(),lon=d["lon"].as<double>(),acc=d["accuracy"].as<double>();
 if(!validPosition(lat,lon,acc,GPS_MAX_ACCURACY_M))return false;
 uint32_t now=millis();
 double dt=(now-prevFix)/1000.0,step=havePrev?distanceM(prevLat,prevLon,lat,lon):0;
 bool moving=havePrev&&plausibleStep(step,dt,fmax((double)GPS_MIN_STEP_M,acc*0.25));
 float reported=d["speed"]|-1.0f;
 if(acc>GPS_RIDE_ACCURACY_M){
   gps.lat=lat;gps.lon=lon;gps.alt=d["altitude"]|0.0;gps.accuracy=acc;gps.received=now;gps.valid=true;gps.speed=0;havePrev=haveTrack=false;dirty=true;return true;
 }
 gps.speed=isfinite(reported)&&reported>=0?constrain(reported,0.0f,45.0f):(moving?float(step/dt):0.0f);
 // Keep a separate route anchor so several small forward movements accumulate.
 if(!haveTrack||!havePrev||dt>15){trackLat=lat;trackLon=lon;trackFix=now;haveTrack=true;appendPoint(lat,lon);}
 else{
   double trackStep=distanceM(trackLat,trackLon,lat,lon),trackDt=(now-trackFix)/1000.0;
   if(plausibleStep(trackStep,trackDt,fmax((double)GPS_MIN_STEP_M,acc*0.25))){tripKm+=trackStep/1000;appendPoint(lat,lon);trackLat=lat;trackLon=lon;trackFix=now;}
   else if(trackDt>15){trackLat=lat;trackLon=lon;trackFix=now;}
 }
 gps.lat=lat;gps.lon=lon;gps.alt=d["altitude"]|0.0;gps.accuracy=acc;gps.received=now;gps.valid=true;
 maxKmh=fmax(maxKmh,gps.speed*3.6);prevLat=lat;prevLon=lon;prevFix=now;havePrev=true;
 if(sdReady){File f=SD.open("/tracks.csv",FILE_APPEND);if(f){f.printf("%lu,%.7f,%.7f,%.2f,%.1f\n",(unsigned long)now,lat,lon,gps.speed*3.6f,acc);f.close();}}
 dirty=true;return true;
}

void addNetwork(String name,String address,int rssi){
 int pos=netCount;
 if(pos==SCAN_CAP){if(rssi<=networks[pos-1].rssi)return;pos--;}else netCount++;
 while(pos>0&&networks[pos-1].rssi<rssi){networks[pos]=networks[pos-1];pos--;}
 networks[pos]={name.length()?name:"(unnamed)",address,rssi};
}
bool scanning(){return scanState==WIFI_SCAN||scanState==BLE_SCAN;}
bool startScan(bool ble,bool survey=false){
 if(scanning()||(surveyActive&&!survey))return false;
 scanStarted=millis();surveyInFlight=survey;
 netCount=scanPage=0;scanIsBle=ble;dirty=true;
 if(ble){
   if(!bleReady){scanState=SCAN_FAILED;scanNote="BLE unavailable";return false;}
   NimBLEScan* s=NimBLEDevice::getScan();s->clearResults();s->setActiveScan(false);s->setMaxResults(SCAN_CAP);
   if(!s->start(3500,false,true)){scanState=SCAN_FAILED;scanNote="BLE scan failed";return false;}
   scanState=BLE_SCAN;scanNote="Listening for BLE adverts...";
 }else{
   WiFi.scanDelete();int n=WiFi.scanNetworks(true,false,true,120);
   if(n==WIFI_SCAN_FAILED){scanState=SCAN_FAILED;scanNote="Wi-Fi scan failed";return false;}
   scanState=WIFI_SCAN;scanNote="Finding nearby access points...";
 }
 return true;
}
void recordSurvey(bool ok,int total,int sum,int peak,const uint16_t* channels=nullptr){
 if(!surveyInFlight)return;surveyInFlight=false;
 if(surveyCount>=SURVEY_CAP){surveyActive=false;return;}
 SurveySample& v=surveySamples[surveyCount++];v={};v.elapsed_ms=millis()-surveyStarted;v.ble=scanIsBle;v.ok=ok;v.count=total>0?total:0;v.average_dbm=total>0?sum/total:0;v.peak_dbm=total>0?peak:0;
 if(channels)for(int i=0;i<14;i++)v.channels[i]=channels[i];
 if(surveyCount>=SURVEY_CAP)surveyActive=false;
 surveyNextAt=millis()+3000;dirty=true;
}
bool startSurvey(){if(surveyActive||scanning())return false;surveyCount=0;surveyStarted=surveyNextAt=millis();surveyNextBle=false;surveyActive=true;dirty=true;return true;}
void stopSurvey(){surveyActive=false;surveyInFlight=false;dirty=true;}
void surveyTask(){if(!surveyActive||scanning())return;if((int32_t)(millis()-surveyNextAt)<0)return;bool ble=surveyNextBle;surveyNextBle=!surveyNextBle;if(!startScan(ble,true)){recordSurvey(false,0,0,0);surveyNextAt=millis()+3000;}}
void scanTask(){
 if(scanning()&&millis()-scanStarted>18000){if(scanIsBle)NimBLEDevice::getScan()->stop();else WiFi.scanDelete();scanState=SCAN_FAILED;scanNote="Scan timed out";recordSurvey(false,0,0,0);dirty=true;return;}
 if(scanState==WIFI_SCAN){int n=WiFi.scanComplete();if(n==WIFI_SCAN_RUNNING)return;
   if(n<0){scanState=SCAN_FAILED;scanNote="Wi-Fi scan failed";recordSurvey(false,0,0,0);}else{
     int sum=0,peak=-127;uint16_t channels[14]={};for(int i=0;i<n;i++){int r=boundedRssi(WiFi.RSSI(i)),ch=WiFi.channel(i);sum+=r;peak=max(peak,r);if(ch>=1&&ch<=14)channels[ch-1]++;addNetwork(WiFi.SSID(i),"CH "+String(ch),r);}
     recordSurvey(true,n,sum,peak,channels);
     scanState=SCAN_COMPLETE;scanNote=String(n)+" access points";
   }WiFi.scanDelete();dirty=true;
 }else if(scanState==BLE_SCAN){NimBLEScan* s=NimBLEDevice::getScan();if(s->isScanning())return;
   NimBLEScanResults res=s->getResults();int n=res.getCount();
   int sum=0,peak=-127,observed=0;for(int i=0;i<n;i++){const NimBLEAdvertisedDevice* dev=res.getDevice(i);if(dev){int r=boundedRssi(dev->getRSSI());sum+=r;peak=max(peak,r);observed++;addNetwork(String(dev->getName().c_str()),"BLE advert",r);}}
   recordSurvey(true,observed,sum,peak);
   s->clearResults();scanState=SCAN_COMPLETE;scanNote=String(n)+" BLE advertisers";dirty=true;
 }
}

// Shared renderer works with an 8-bit framebuffer or the physical panel.
template<class D> void label(D&d,const String&s,int x,int y,int f=1,uint16_t col=0){d.setTextColor(col?col:th().muted);d.drawString(s,x,y,f);}
template<class D> void center(D&d,const String&s,int x,int y,int f=2,uint16_t col=0){d.setTextColor(col?col:th().text);d.drawCentreString(s,x,y,f);}
template<class D> void card(D&d,int x,int y,int w,int h){d.fillRoundRect(x,y,w,h,8,th().panel);d.drawRoundRect(x,y,w,h,8,th().line);}
template<class D> void button(D&d,const String&s,int x,int y,int w,int h,bool primary=false){uint16_t c=primary?th().accent:th().panel;d.fillRoundRect(x,y,w,h,6,c);if(!primary)d.drawRoundRect(x,y,w,h,6,th().line);center(d,s,x+w/2,y+(h-16)/2,2,primary?th().bg:th().text);}
template<class D> void emblem(D&d,int cx,int cy,int r,uint16_t color){
 // Original geometric spider mark, sized for inexpensive TFT drawing.
 d.fillCircle(cx,cy-r/4,r/5,color);d.fillEllipse(cx,cy+r/8,r/5,r/3,color);
 for(int side=-1;side<=1;side+=2){for(int i=0;i<4;i++){
   int y=cy-r/3+i*r/4,ex=cx+side*(r/2+i*r/12),ey=cy-r+i*r/2;
   d.drawLine(cx+side*r/6,y,ex,y-r/5,color);d.drawLine(ex,y-r/5,cx+side*r,ey,color);
 }}
}
template<class D> void header(D&d,const char* name){
 d.fillRect(0,0,d.width(),d.height(),th().bg);d.fillRect(0,0,320,26,th().panel);
 emblem(d,16,13,9,th().accent);label(d,name,32,6,2,th().text);
 d.fillCircle(217,9,3,phoneOnline()?GOOD:WARN);
 label(d,phoneOnline()?"LINK ON":(WiFi.softAPgetStationNum()?"WI-FI":"LINK OFF"),225,5,1,phoneOnline()?GOOD:WARN);
 d.fillCircle(217,19,3,live()?GOOD:WARN);
 label(d,live()?"GPS LIVE":(freshFix(gps.valid,millis(),gps.received,GPS_STALE_MS)&&gps.accuracy>GPS_RIDE_ACCURACY_M?"LOW ACC":"GPS WAIT"),225,15,1,live()?GOOD:WARN);
 d.drawFastHLine(0,26,320,th().line);
}
template<class D> void footer(D&d,const char* right=""){d.fillRect(0,215,320,25,th().panel);d.drawFastHLine(0,215,320,th().line);
 label(d,screen==HOME?"SPIDEY / V2.1":"< HOME",9,223,1,th().text);label(d,trimText(right,29),128,223,1);}
template<class D> void gauge(D&d,int cx,int cy,int radius,float value){
 float maxVal=miles?40:60;int active=constrain((int)(value/maxVal*40),0,40);
 for(int i=0;i<41;i++){
   float a=(135+i*270.0/40)*DEG_TO_RAD;int x=cx+cos(a)*radius,y=cy+sin(a)*radius;
   int x2=cx+cos(a)*(radius-5),y2=cy+sin(a)*(radius-5);
   uint16_t col=i<=active&&value>0?th().accent:th().line;
   d.drawLine(x,y,x2,y2,col);d.drawLine(x+1,y,x2+1,y2,col);
 }
 center(d,live()?String(value,1):"--.-",cx,cy-19,4);
 center(d,speedUnit(),cx,cy+13,2,th().muted);
}
template<class D> void stat(D&d,const char*name,String val,const char*unit,int x,int y,int w,int h){
 card(d,x,y,w,h);label(d,name,x+9,y+9,1);label(d,val,x+9,y+21,2,th().text);label(d,unit,x+w-34,y+h-12,1,th().muted);
}
template<class D> void home(D&d){
 header(d,"SPIDEY OS");
 label(d,"RIDE COMMAND",10,34,1,th().accent);
 label(d,hms(millis()-tripStart),254,34,1);
 const char* names[]={"SPEED","TIMER","GPS ROUTE","RF / BLE","SETTINGS","ABOUT"};
 String values[]={live()?String(units(speedKmh()),1)+" "+speedUnit():"Waiting for GPS",hms(timerValue()),String(routeCount)+" route pts",surveyActive?"Survey active":scanning()?"Scanning...":"Scan nearby",th().name,"ESP32 / CYD"};
 const char* marks[]={"SPD","TMR","GPS","RF","CFG","SYS"};
 for(int i=0;i<6;i++){int x=8+(i%2)*156,y=48+(i/2)*54;card(d,x,y,148,48);d.fillRoundRect(x+7,y+7,30,34,5,th().bg);center(d,marks[i],x+22,y+19,1,th().accent);label(d,names[i],x+44,y+6,2,th().text);label(d,trimText(values[i],17),x+44,y+29,1);}
 footer(d,phoneOnline()?"PHONE ONLINE":WiFi.softAPgetStationNum()?"WIFI / START APP":apReady?"AWAITING PHONE":"AP OFFLINE");
}
template<class D> void speedScreen(D&d){
 header(d,"SPEEDOMETER");card(d,8,35,190,173);gauge(d,103,112,65,units(speedKmh()));
 center(d,live()?"LIVE PHONE GPS":freshFix(gps.valid,millis(),gps.received,GPS_STALE_MS)&&gps.accuracy>GPS_RIDE_ACCURACY_M?"LOW ACCURACY":phoneOnline()?"WAITING FOR GPS":"START PHONE APP",103,183,1,live()?GOOD:WARN);
 stat(d,"MAX",String(units(maxKmh),1),speedUnit(),205,35,107,53);
 stat(d,"AVERAGE",String(units(avgKmh()),1),speedUnit(),205,94,107,53);
 stat(d,"DISTANCE",String(units(tripKm),2),distUnit(),205,153,107,55);
 footer(d,"TAP HOME TO RETURN");
}
template<class D> void timerScreen(D&d){
 header(d,"TIME LAB");button(d,"STOPWATCH",8,34,148,29,!countdown);button(d,"COUNTDOWN",164,34,148,29,countdown);
 card(d,8,69,304,78);
 center(d,hms(timerValue()),160,81,6,timerDone?WARN:th().text);
 center(d,timerDone?"TIME IS UP":(swRunning?"RUNNING":"READY"),160,132,1,timerDone?WARN:th().muted);
 button(d,swRunning?"PAUSE":"START",8,154,100,30,true);button(d,"RESET",114,154,92,30);button(d,countdown?"+ 1 MIN":"LAP",212,154,100,30);
 if(countdown){button(d,"- 1 MIN",8,187,100,24);label(d,"Set duration while paused",116,195,1);}
 else label(d,"LAPS "+String(laps)+"   LAST "+hms(lapMs),9,193,1);
 footer(d,"");
}
template<class D> void mapScreen(D&d){
 header(d,"GPS ROUTE");card(d,8,35,200,172);card(d,215,35,97,172);
 for(int i=1;i<=4;i++)d.drawFastHLine(18,37+i*32,180,th().line);
 for(int i=1;i<=4;i++)d.drawFastVLine(10+i*39,45,150,th().line);
 if(routeCount){
   TrackPoint first=pointAt(0);double lowLat=first.lat,hiLat=first.lat,lowLon=first.lon,hiLon=first.lon;
   for(int i=1;i<routeCount;i++){TrackPoint p=pointAt(i);lowLat=fmin(lowLat,p.lat);hiLat=fmax(hiLat,p.lat);lowLon=fmin(lowLon,p.lon);hiLon=fmax(hiLon,p.lon);}
   double cosLat=fmax(0.01,cos(first.lat*DEG_TO_RAD));
   double scale=fmax(0.0001,fmax((hiLat-lowLat)/140,(hiLon-lowLon)*cosLat/174));
   int px=0,py=0;
   for(int i=0;i<routeCount;i++){TrackPoint p=pointAt(i);int x=108+(p.lon-(lowLon+hiLon)/2)*cosLat/scale,y=121-(p.lat-(lowLat+hiLat)/2)/scale;
     if(i)d.drawLine(px,py,x,y,th().accent);px=x;py=y;}
   d.fillCircle(px,py,5,th().accent);d.drawCircle(px,py,8,th().text);
 }else center(d,gps.valid&&gps.accuracy>GPS_RIDE_ACCURACY_M?"LOW GPS ACCURACY":"WAITING FOR FIX",108,113,2,WARN);
 label(d,"ROUTE TRACE",18,43,1,th().muted);
 label(d,"LATITUDE",224,45,1);label(d,gps.valid?String(gps.lat,4):"--",220,58,1,th().text);
 label(d,"LONGITUDE",224,87,1);label(d,gps.valid?String(gps.lon,4):"--",220,100,1,th().text);
 label(d,"ACCURACY",224,129,1);label(d,gps.valid?String(gps.accuracy,1)+"m":"--",224,142,2,th().text);
 label(d,live()?"LIVE":gps.valid&&freshFix(gps.valid,millis(),gps.received,GPS_STALE_MS)?"LOW ACC":"STALE / NONE",224,182,1,live()?GOOD:WARN);
 footer(d,"NO OFFLINE BASEMAP");
}
template<class D> void scanScreen(D&d){
 header(d,"SIGNAL RADAR");button(d,"WI-FI",8,34,95,31,!scanIsBle&&!surveyActive);button(d,"BLE",111,34,95,31,scanIsBle&&!surveyActive);button(d,surveyActive?"STOP":"SURVEY",214,34,98,31,surveyActive);
 label(d,trimText(surveyActive?String("SURVEY ")+surveyCount+"/"+SURVEY_CAP+" / "+scanNote:scanNote,48),10,72,1,scanning()?WARN:th().muted);
 if(scanning()){
   int angle=(millis()/12)%360;
   d.drawCircle(160,134,40,th().line);d.drawCircle(160,134,24,th().line);d.drawFastHLine(120,134,80,th().line);d.drawFastVLine(160,94,80,th().line);
   d.drawLine(160,134,160+cos(angle*DEG_TO_RAD)*40,134+sin(angle*DEG_TO_RAD)*40,th().accent);
 }else if(!netCount)center(d,"NO RESULTS",160,127,2,th().muted);
 else for(int i=0;i<4&&scanPage*4+i<netCount;i++){auto &n=networks[scanPage*4+i];int y=88+i*25;
   d.fillRoundRect(8,y,304,23,4,th().panel);label(d,trimText(n.name,23),15,y+4,1,th().text);
   label(d,String(n.rssi)+" dBm",253,y+4,1,n.rssi>-65?GOOD:WARN);
   label(d,n.address,15,y+14,1,th().muted);}
 footer(d,surveyCount?("JSON "+String(surveyCount)+" via phone").c_str():"");
 if(netCount>4&&!scanning()&&!surveyActive&&!surveyCount){label(d,"< PREV",119,224,1,th().text);label(d,String(scanPage+1)+"/"+String((netCount+3)/4),186,224,1);label(d,"NEXT >",264,224,1,th().text);}
}
template<class D> void settings(D&d){
 header(d,"SETTINGS");
 label(d,"COLOR THEME",10,36,1);
 for(int i=0;i<4;i++){int x=8+i*78;card(d,x,50,72,42);d.fillCircle(x+36,63,7,themes[i].accent);center(d,themes[i].name,x+36,77,1,themeIndex==i?th().accent:th().text);if(themeIndex==i)d.drawRoundRect(x,50,72,42,8,th().accent);}
 button(d,miles?"Units: MPH":"Units: KM/H",8,99,148,34);button(d,animations?"Motion: ON":"Motion: OFF",164,99,148,34);
 button(d,"RESET TRIP",8,142,148,34);button(d,"REBOOT",164,142,148,34);
 label(d,phoneOnline()?(internetKnown?(phoneInternet?"PHONE INTERNET ONLINE":"PHONE INTERNET OFFLINE"):"PHONE INTERNET UNKNOWN"):"PHONE LINK OFFLINE",9,183,1,phoneOnline()?GOOD:WARN);label(d,"192.168.4.1  /  320 x 240",9,198,1);
 footer(d,"");
}
template<class D> void about(D&d){
 header(d,"ABOUT");emblem(d,160,72,29,th().accent);center(d,"SPIDEY OS",160,106,4);
 center(d,"V2.1 / CYD EDITION",160,139,2,th().accent);
 center(d,"Created by Noorzzz / Hiddie",160,166,2);
 center(d,"ESP32  |  ILI9341  |  320 x 240",160,189,1,th().muted);footer(d,"");
}
template<class D> void confirm(D&d){
 header(d,confirmReset?"RESET RIDE":"RESTART");center(d,confirmReset?"Reset current ride?":"Restart SPIDEY OS?",160,73,4);center(d,confirmReset?"The SD log will be kept.":"Current ride and timer state will reset.",160,122,1,th().muted);
 button(d,"CANCEL",12,155,143,42);button(d,confirmReset?"RESET":"REBOOT",165,155,143,42,true);footer(d,"");
}
template<class D> void drawScreen(D&d){
 switch(screen){case HOME:home(d);break;case SPEED:speedScreen(d);break;case TIMER:timerScreen(d);break;case MAP:mapScreen(d);break;case SCANNER:scanScreen(d);break;case SETTINGS:settings(d);break;case ABOUT:about(d);break;case CONFIRM:confirm(d);break;}
}
void render(){if(spriteReady){frame.resetViewport();frame.fillSprite(th().bg);drawScreen(frame);frame.pushSprite(0,0);}else{tft.resetViewport();drawScreen(tft);}dirty=false;lastRender=millis();}
void bootStage(const char* msg,int pct){
 tft.fillRect(8,158,304,64,th().bg);center(tft,msg,160,161,2);
 tft.fillRoundRect(35,188,250,9,4,th().line);tft.fillRoundRect(35,188,pct*250/100,9,4,th().accent);
 center(tft,String(pct)+"%",160,204,1,th().muted);
}
void bootAnimation(){
 tft.fillScreen(th().bg);
 for(int i=1;i<=24;i+=animations?1:24){tft.fillRect(75,5,170,108,th().bg);tft.drawCircle(160,58,42,th().line);tft.drawCircle(160,58,49,th().line);emblem(tft,160,58,16+i,th().accent);if(animations)delay(22);}
 emblem(tft,160,58,40,th().accent);
 center(tft,"SPIDEY OS",160,114,4);center(tft,"CYD EDITION / V2.1",160,143,1,th().muted);
 bootStage("Display online",10);
}
void go(Screen next){screen=next;dirty=true;}
void touchTask(){
 int x=0,y=0;bool down=touch.point(x,y);if(!down){pressed=false;return;}if(pressed)return;pressed=true;
 if(screen!=HOME&&y>=215&&x<110){go(HOME);return;}
 switch(screen){
 case HOME:if(y>=48&&y<210){int row=(y-48)/54;if(row<3){Screen scenes[]={SPEED,TIMER,MAP,SCANNER,SETTINGS,ABOUT};go(scenes[row*2+(x>=160)]);}}break;
 case TIMER:
   if(y>=34&&y<64){bool next=x>=160;if(next!=countdown){countdown=next;resetTimer();}}
   else if(y>=154&&y<185){if(x<110)timerToggle();else if(x<210)resetTimer();else if(countdown){if(!swRunning){timerDuration=min(timerDuration+60000UL,99UL*60000);resetTimer();}}else if(swRunning){laps++;lapMs=elapsed();dirty=true;}}
   else if(countdown&&y>=187&&y<211&&x<110&&!swRunning){timerDuration=max(60000UL,timerDuration-60000UL);resetTimer();}
   break;
 case SCANNER:if(y>=34&&y<65){if(x>=210){if(surveyActive)stopSurvey();else startSurvey();}else if(!surveyActive)startScan(x>=107);}else if(y>=215&&netCount>4&&!scanning()&&!surveyActive&&!surveyCount){if(x<230)scanPage=max(0,scanPage-1);else scanPage=min((netCount-1)/4,scanPage+1);dirty=true;}break;
 case SETTINGS:
   if(y>=50&&y<92){themeIndex=constrain((x-8)/78,0,3);saveSettings();}
   else if(y>=99&&y<133){if(x<160)miles=!miles;else animations=!animations;saveSettings();}
   else if(y>=142&&y<176){confirmReset=x<160;go(CONFIRM);}break;
 case CONFIRM:if(y>=155&&y<198){if(x<160)go(SETTINGS);else if(confirmReset){resetTrip();go(SETTINGS);}else{rebootPending=true;rebootAt=millis();}}break;
 default:break;
 }
}

void reply(int code,const char* body){http.send(code,"application/json",body);}
void gpsPost(){
 if(!http.hasArg("plain")||http.arg("plain").length()>1024){reply(400,"{\"ok\":false,\"error\":\"missing or oversized JSON\"}");return;}
 JsonDocument d;if(deserializeJson(d,http.arg("plain"))){reply(400,"{\"ok\":false,\"error\":\"invalid JSON\"}");return;}
 markPhone();phoneGpsOn=true;
 if(!acceptFix(d)){reply(422,"{\"ok\":false,\"error\":\"invalid coordinates or GPS accuracy > 100 m\"}");return;}
 reply(200,"{\"ok\":true}");
}
void statusGet(){
 JsonDocument d;d["version"]="2.1";d["gps"]=live();d["gps_state"]=gpsState();d["gps_age_ms"]=gps.valid?millis()-gps.received:0;
 d["phone_online"]=phoneOnline();d["phone_connected"]=WiFi.softAPgetStationNum()>0;d["phone_gps_on"]=phoneGpsOn&&phoneOnline();d["internet_known"]=internetKnown&&phoneOnline();d["phone_internet"]=phoneInternet&&phoneOnline();d["survey_active"]=surveyActive;d["survey_count"]=surveyCount;d["embedded_ui"]=true;d["display_width"]=tft.width();d["display_height"]=tft.height();d["has_fix"]=gps.valid;d["speed_kmh"]=speedKmh();d["lat"]=gps.lat;d["lon"]=gps.lon;d["accuracy"]=gps.accuracy;
 d["trip_km"]=tripKm;d["max_kmh"]=maxKmh;d["avg_kmh"]=avgKmh();d["trip_ms"]=millis()-tripStart;
 d["sd"]=sdReady;d["fs"]=fsReady;d["ap"]=apReady;d["ble"]=bleReady;d["clients"]=WiFi.softAPgetStationNum();d["heap"]=ESP.getFreeHeap();d["theme"]=themeIndex;d["miles"]=miles;d["motion"]=animations;
 d["timer_ms"]=timerValue();d["timer_running"]=swRunning;d["countdown"]=countdown;d["timer_duration"]=timerDuration;d["laps"]=laps;d["lap_ms"]=lapMs;
 String s;serializeJson(d,s);http.send(200,"application/json",s);
}
void phonePost(){
 JsonDocument d;if(!http.hasArg("plain")||http.arg("plain").length()>512||deserializeJson(d,http.arg("plain"))){reply(400,"{\"error\":\"invalid heartbeat\"}");return;}
 markPhone();phoneGpsOn=d["gps_on"]|false;internetKnown=d["internet"].is<bool>();phoneInternet=d["internet"]|false;
 reply(200,"{\"ok\":true}");
}
void surveyGet(){
 JsonDocument d;d["schema"]="spidey.radio-survey.v1";d["active"]=surveyActive;d["count"]=surveyCount;d["capacity"]=SURVEY_CAP;d["scope"]="passive 2.4 GHz Wi-Fi and BLE; aggregate metadata only";
 JsonArray samples=d["samples"].to<JsonArray>();for(unsigned i=0;i<surveyCount;i++){const auto& v=surveySamples[i];JsonObject o=samples.add<JsonObject>();o["elapsed_ms"]=v.elapsed_ms;o["kind"]=v.ble?"ble":"wifi";o["ok"]=v.ok;o["observations"]=v.count;if(v.count){o["average_dbm"]=v.average_dbm;o["peak_dbm"]=v.peak_dbm;}if(!v.ble){JsonArray chans=o["channels_1_to_14"].to<JsonArray>();for(int c=0;c<14;c++)chans.add(v.channels[c]);}}
 String out;serializeJson(d,out);http.send(200,"application/json",out);
}
void routeGet(){JsonDocument d;JsonArray arr=d["points"].to<JsonArray>();for(int i=0;i<routeCount;i++){auto p=pointAt(i);JsonArray row=arr.add<JsonArray>();row.add(p.lat);row.add(p.lon);}String s;serializeJson(d,s);http.send(200,"application/json",s);}
void scanGet(){JsonDocument d;d["scanning"]=scanning();d["kind"]=scanIsBle?"ble":"wifi";d["message"]=scanNote;JsonArray rows=d["networks"].to<JsonArray>();for(int i=0;i<netCount;i++){auto n=rows.add<JsonObject>();n["name"]=networks[i].name;n["address"]=networks[i].address;n["rssi"]=networks[i].rssi;}String s;serializeJson(d,s);http.send(200,"application/json",s);}
void controlPost(){
 JsonDocument d;if(deserializeJson(d,http.arg("plain"))){reply(400,"{\"error\":\"invalid JSON\"}");return;}String action=d["action"]|"";
 if(action=="reset_trip")resetTrip();else if(action=="timer_toggle")timerToggle();else if(action=="timer_reset")resetTimer();else if(action=="timer_mode"){countdown=d["countdown"]|false;resetTimer();}
 else if(action=="timer_duration"){if(swRunning){reply(409,"{\"error\":\"pause timer first\"}");return;}timerDuration=constrain(d["minutes"]|5,1,99)*60000UL;resetTimer();}
 else if(action=="lap"){if(swRunning&&!countdown){laps++;lapMs=elapsed();dirty=true;}}
 else if(action=="theme"){themeIndex=constrain(d["index"]|0,0,3);saveSettings();}
 else if(action=="units"){miles=d["miles"]|false;saveSettings();}
 else if(action=="motion"){animations=d["enabled"]|true;saveSettings();}
 else if(action=="survey_start"){if(!startSurvey()){reply(409,"{\"error\":\"scan busy\"}");return;}}
 else if(action=="survey_stop"){stopSurvey();}
 else if(action=="reboot"){rebootPending=true;rebootAt=millis();}
 else{reply(400,"{\"error\":\"unknown action\"}");return;}
 reply(200,"{\"ok\":true}");
}
void setup(){
 Serial.begin(115200);
 preferencesReady=prefs.begin("spidey",false);
 if(preferencesReady){themeIndex=constrain(prefs.getUChar("theme",0),0,3);miles=prefs.getBool("miles",false);animations=prefs.getBool("motion",true);}
 pinMode(TFT_BL,OUTPUT);digitalWrite(TFT_BL,HIGH);tft.init();tft.setRotation(TFT_ROTATION);bootAnimation();
 touch.begin();bootStage("Touch interface ready",25);
 SPI.begin(SD_CLK,SD_MISO,SD_MOSI,SD_CS);sdReady=SD.begin(SD_CS,SPI);ensureLog();
 bootStage(sdReady?"SD logging ready":"No SD - logging disabled",40);
 fsReady=LittleFS.begin(false);bootStage("Embedded companion ready",55);
 WiFi.mode(WIFI_AP_STA);apReady=WiFi.softAP(AP_SSID,AP_PASSWORD);bootStage(apReady?"Wi-Fi access point online":"Wi-Fi startup failed",70);
 http.on("/",HTTP_GET,[]{http.sendHeader("Content-Encoding","gzip");http.sendHeader("Cache-Control","no-store");http.send_P(200,PSTR("text/html; charset=utf-8"),reinterpret_cast<const char*>(COMPANION_HTML_GZ),COMPANION_HTML_GZ_LEN);});
 http.on("/api/phone",HTTP_POST,phonePost);http.on("/api/survey",HTTP_GET,surveyGet);
 http.on("/api/gps",HTTP_POST,gpsPost);http.on("/api/status",HTTP_GET,statusGet);http.on("/api/route",HTTP_GET,routeGet);
 http.on("/api/scan",HTTP_GET,scanGet);http.on("/api/scan",HTTP_POST,[]{if(startScan(http.arg("kind")=="ble"))reply(202,"{\"scan\":\"started\"}");else reply(409,"{\"error\":\"scan busy or unavailable\"}");});
 http.on("/api/control",HTTP_POST,controlPost);
 http.on("/api/tracks.csv",HTTP_GET,[]{if(!sdReady||!SD.exists("/tracks.csv")){http.send(404,"text/plain","No SD route log");return;}File f=SD.open("/tracks.csv");http.sendHeader("Content-Disposition","attachment; filename=tracks.csv");http.streamFile(f,"text/csv");f.close();});
 http.begin();bootStage("Local API running",82);
 NimBLEDevice::init(BLE_NAME);bleReady=NimBLEDevice::isInitialized();bootStage(bleReady?"BLE radio ready":"BLE unavailable",92);
 frame.setColorDepth(8);spriteReady=frame.createSprite(tft.width(),tft.height())!=nullptr;
 bootStage("System ready",100);if(animations)delay(280);tripStart=millis();render();
}
void loop(){
 http.handleClient();scanTask();surveyTask();touchTask();
 if(countdown&&swRunning&&elapsed()>=timerDuration){swElapsed=timerDuration;swRunning=false;timerDone=true;dirty=true;}
 if(rebootPending&&millis()-rebootAt>250){ESP.restart();}
 uint32_t period=(screen==SCANNER&&scanning())?100:(screen==TIMER?100:screen==SPEED?250:750);
 if(dirty||millis()-lastRender>=period)render();
 delay(4);
}
