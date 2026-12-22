// SPDX-License-Identifier: GPL-3.0-or-later
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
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
#include "lab.h"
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
enum Screen{HOME,SPEED,TIMER,MAP,SCANNER,SETTINGS,ABOUT,CONFIRM,RADIO_DETAIL,SURVEY_CONFIRM,LAB,LAB_ENABLE,LAB_SCENARIO};
Screen screen=HOME;
bool dirty=true,pressed=false,rebootPending=false,confirmReset=false;
uint32_t rebootAt=0,lastRender=0;
// Session-only mode: never enabled automatically on boot.
bool labEnabled=false,labRan=false,labChecks[LAB_TEST_COUNT]={};
uint8_t labScenario=0;
uint32_t labTestAt=0;
const char* const labNames[]={"Body size bounds","Malformed JSON","Coordinate bounds","Stale GPS fix","Replay guard","Action allow-list"};
const char* const labScenarioNames[]={"Rogue AP alert","Link interruption","BLE advert spike"};
const char* const labScenarioEvents[][3]={
 {"Training AP: WPA2","Same name: open mode","Unexpected security change"},
 {"Synthetic: link healthy","Synthetic: repeated dropouts","Cause cannot be proven"},
 {"Synthetic: 2 adverts","Synthetic: 50 adverts","Unusual observation rate"}};
const char* const labScenarioAdvice[]={"Verify the trusted AP identity.","Check logs; do not infer an attack.","Review only authorized inventory."};
void setLabMode(bool enabled){
 labEnabled=enabled;labRan=false;labScenario=0;labTestAt=0;memset(labChecks,0,sizeof labChecks);
 if(!enabled&&(screen==LAB||screen==LAB_SCENARIO||screen==LAB_ENABLE))screen=SETTINGS;
 dirty=true;
}
bool parseObject(const String& body,JsonDocument& doc,size_t maxSize){
 return boundedBody(body.length(),maxSize)&&!deserializeJson(doc,body)&&doc.is<JsonObject>();
}
void runLabChecks(){
 if(!labEnabled)return;
 JsonDocument good,bad,array;
 labChecks[0]=labBodyBounds();
 labChecks[1]=parseObject("{\"ok\":true}",good,1024)&&!parseObject("{broken",bad,1024)&&!parseObject("[]",array,1024);
 labChecks[2]=labPositionBounds();
 labChecks[3]=labStaleFix();
 labChecks[4]=labReplay();
 labChecks[5]=labActionList();
 labRan=true;labTestAt=millis();dirty=true;
}
unsigned labPassCount(){unsigned n=0;for(bool pass:labChecks)if(pass)n++;return n;}
bool defaultApPassword(){return strcmp(AP_PASSWORD,"spideybike01")==0;}


struct Fix{double lat=0,lon=0,alt=0;float speed=0,rawSpeed=0,accuracy=999,speedAccuracy=-1;uint32_t received=0;bool valid=false,speedValid=false,reportedSpeed=false;}gps;
struct TrackPoint{double lat,lon;};
constexpr int TRACK_CAP=180;
TrackPoint route[TRACK_CAP]; int routeStart=0,routeCount=0;
double tripKm=0,maxKmh=0,prevLat=0,prevLon=0,trackLat=0,trackLon=0;
uint32_t tripStart=0,prevFix=0,trackFix=0;
bool havePrev=false,haveTrack=false;
uint32_t phoneAt=0;bool phoneSeen=false,phoneInternet=false,internetKnown=false,phoneGpsOn=false;
String providerState="waiting",fixSession="";uint64_t fixStamp=0;int satellites=-1;uint32_t fixesReceived=0,fixesRejected=0,nativeAt=0;bool nativeSeen=false;
uint32_t swStart=0,swElapsed=0,timerDuration=5*60000UL,lapMs=0;
bool swRunning=false,countdown=false,timerDone=false;
uint16_t laps=0;
constexpr int SCAN_CAP=18;
RadioObservation scanWork[SCAN_CAP],wifiResults[SCAN_CAP],bleResults[SCAN_CAP],selectedRadio;
int workCount=0,wifiCount=0,bleCount=0,scanPage=0;
bool viewBle=false;
RadioObservation* results(){return viewBle?bleResults:wifiResults;}
int resultCount(){return viewBle?bleCount:wifiCount;}
enum ScanState{IDLE,WIFI_SCAN,BLE_SCAN,SCAN_COMPLETE,SCAN_FAILED,SCAN_STOPPING};
ScanState scanState=IDLE;
bool scanIsBle=false,manualActive=false,manualBle=false;
String scanNote="Select Wi-Fi or BLE";
bool surveyActive=false,surveyInFlight=false,surveyNextBle=false;
uint32_t surveyStarted=0,surveyNextAt=0,scanStarted=0,manualNextAt=0,stopAt=0;
unsigned surveyCount=0,surveyDetailCount=0,surveyDetailsDropped=0;
SurveySample surveySamples[SURVEY_CAP];
SurveyDetail surveyDetails[SURVEY_DETAIL_CAP];
uint16_t latestWifiChannels[14]={};
const char* authLabel(uint8_t a){
 switch(a){case WIFI_AUTH_OPEN:return "OPEN";case WIFI_AUTH_WEP:return "WEP";case WIFI_AUTH_WPA_PSK:return "WPA";case WIFI_AUTH_WPA2_PSK:return "WPA2";case WIFI_AUTH_WPA_WPA2_PSK:return "WPA/WPA2";case WIFI_AUTH_WPA2_ENTERPRISE:return "WPA2 enterprise";case WIFI_AUTH_WPA3_PSK:return "WPA3";case WIFI_AUTH_WPA2_WPA3_PSK:return "WPA2/WPA3";case WIFI_AUTH_WAPI_PSK:return "WAPI";case WIFI_AUTH_WPA3_ENT_192:return "WPA3 enterprise";default:return "Unknown";}
}
const char* securityNote(uint8_t a){return a==WIFI_AUTH_OPEN?"No link encryption advertised":a==WIFI_AUTH_WEP||a==WIFI_AUTH_WPA_PSK||a==WIFI_AUTH_WPA_WPA2_PSK?"Legacy mode advertised":"Advertised mode only";}
bool phoneOnline(){return freshFix(phoneSeen,millis(),phoneAt,PHONE_STALE_MS);}
const char* gpsState(){
 if(phoneGpsOn&&freshFix(gps.valid,millis(),gps.received,GPS_STALE_MS)) return gps.accuracy<=GPS_RIDE_ACCURACY_M?"live":"low_accuracy";
 if(!WiFi.softAPgetStationNum())return "phone_disconnected";
 if(!phoneOnline())return "bridge_offline";
 if(!phoneGpsOn)return "gps_off";
 if(providerState=="location_off")return "location_off";
 if(gps.valid)return "stale";
 return "waiting";
}
void markPhone(){phoneSeen=true;phoneAt=millis();dirty=true;}


bool live(){return phoneGpsOn&&freshFix(gps.valid,millis(),gps.received,GPS_STALE_MS)&&gps.accuracy<=GPS_RIDE_ACCURACY_M;}
bool speedLive(){return live()&&gps.speedValid&&freshFix(gps.valid,millis(),gps.received,GPS_SPEED_STALE_MS);}
float speedKmh(){return speedLive()?gps.speed*3.6f:0;}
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
void updatePhone(JsonDocument& d){
 markPhone();
 bool native=d["provider_state"].is<const char*>();
 if(native){nativeSeen=true;nativeAt=millis();providerState=trimText(d["provider_state"].as<String>(),24);
   if(d["satellites"].is<int>())satellites=constrain(d["satellites"].as<int>(),0,100);
   else if(providerState=="off")satellites=-1;
 }
 if(native||!freshFix(nativeSeen,millis(),nativeAt,PHONE_STALE_MS)){
   bool on=d["gps_on"]|false;
   // Old browser heartbeats cannot interrupt an active native ride.
   if(phoneGpsOn&&!on&&!d["lat"].is<double>()){gps.speedValid=false;havePrev=haveTrack=false;}
   phoneGpsOn=on;
 }
 if(d["internet"].is<bool>()){internetKnown=true;phoneInternet=d["internet"]|false;}
}
bool acceptFix(JsonDocument& d){
 if(!d["lat"].is<double>()||!d["lon"].is<double>()||!d["accuracy"].is<double>())return false;
 double lat=d["lat"].as<double>(),lon=d["lon"].as<double>(),acc=d["accuracy"].as<double>();
 uint32_t age=d["age_ms"]|0U;
 if(!validFixInput(lat,lon,acc,age,GPS_MAX_ACCURACY_M))return false;
 uint32_t now=millis(),sample=now-age;
 String session=d["session"]|"";
 uint64_t stamp=d["fix_elapsed_ms"]|uint64_t(0);
 bool timed=session.length()>0&&session.length()<=40&&stamp>0, same=timed&&fixSession==session&&fixStamp>0;
 if(timed&&!newFixStamp(fixStamp,stamp,same))return false;
 double dt=same?double(stamp-fixStamp)/1000.0:double(uint32_t(sample-prevFix))/1000.0;
 if(timed&&!same){havePrev=haveTrack=false;gps.speedValid=false;}
 if(timed){fixSession=session;fixStamp=stamp;}else{fixSession="";fixStamp=0;}
 double step=havePrev?distanceM(prevLat,prevLon,lat,lon):0;
 bool prevGood=havePrev&&dt>0&&dt<=12;
 // Don't bridge a long outage or a large impossible jump with route distance.
 if(prevGood&&step>fmax(25.0,35.0*dt+acc)){havePrev=haveTrack=false;gps.speedValid=false;prevGood=false;}
 float reported=d["speed"]|-1.0f;
 float uncertainty=d["speed_accuracy"]|NAN;
 if(acc>GPS_RIDE_ACCURACY_M){
   gps.lat=lat;gps.lon=lon;gps.alt=d["altitude"]|0.0;gps.accuracy=acc;gps.received=sample;gps.valid=true;gps.speedValid=false;gps.speed=0;havePrev=haveTrack=false;dirty=true;return true;
 }
 double anchorDt=haveTrack?double(uint32_t(sample-trackFix))/1000.0:0;
 double anchorStep=haveTrack?distanceM(trackLat,trackLon,lat,lon):0;
 SpeedEstimate estimate=estimateSpeed(reported,uncertainty,anchorStep,anchorDt,acc);
 bool wasValid=gps.speedValid&&prevGood;
 gps.speed=smoothSpeed(gps.speed,estimate.metresPerSecond,dt,wasValid);
 gps.rawSpeed=estimate.metresPerSecond;gps.speedValid=estimate.valid;gps.reportedSpeed=estimate.reported;gps.speedAccuracy=isfinite(uncertainty)?uncertainty:-1;
 if(!haveTrack||!prevGood){trackLat=lat;trackLon=lon;trackFix=sample;haveTrack=true;appendPoint(lat,lon);}
 else if(estimate.valid&&estimate.reported&&estimate.metresPerSecond==0){trackLat=lat;trackLon=lon;trackFix=sample;}
 else if(plausibleStep(anchorStep,anchorDt,fmax(2.0,acc*0.35))&&(estimate.valid||anchorStep>=fmax(4.0,acc*0.7))){
   tripKm+=anchorStep/1000;appendPoint(lat,lon);trackLat=lat;trackLon=lon;trackFix=sample;
 }else if(anchorDt>12){trackLat=lat;trackLon=lon;trackFix=sample;}
 gps.lat=lat;gps.lon=lon;gps.alt=d["altitude"]|0.0;gps.accuracy=acc;gps.received=sample;gps.valid=true;
 if(gps.speedValid)maxKmh=fmax(maxKmh,gps.speed*3.6);
 prevLat=lat;prevLon=lon;prevFix=sample;havePrev=true;
 if(sdReady){File f=SD.open("/tracks.csv",FILE_APPEND);if(f){f.printf("%lu,%.7f,%.7f,%.2f,%.1f\n",(unsigned long)sample,lat,lon,gps.speedValid?gps.speed*3.6f:-1.f,acc);f.close();}}
 dirty=true;return true;
}

RadioObservation makeObservation(const String& name,int rssi,bool ble){
 RadioObservation n={};n.ble=ble;n.rssi=boundedRssi(rssi);n.auth=255;
 String text=name.length()?name:"(unnamed)";
 // Limit presentation to readable ASCII; never store raw advertisement payloads.
 for(unsigned i=0;i<32&&i<text.length();i++){unsigned char c=text[i];n.name[i]=c>=32&&c<127?c:'?';}
 return n;
}
void addNetwork(const RadioObservation& n){
 int pos=workCount;
 if(pos==SCAN_CAP){if(n.rssi<=scanWork[pos-1].rssi)return;pos--;}else workCount++;
 while(pos>0&&scanWork[pos-1].rssi<n.rssi){scanWork[pos]=scanWork[pos-1];pos--;}
 scanWork[pos]=n;
}
bool scanning(){return scanState==WIFI_SCAN||scanState==BLE_SCAN||scanState==SCAN_STOPPING;}
bool startScan(bool ble,bool survey=false){
 if(scanning()||(surveyActive&&!survey))return false;
 scanStarted=millis();surveyInFlight=survey;workCount=0;scanIsBle=ble;dirty=true;
 if(ble){
   if(!bleReady){scanState=SCAN_FAILED;scanNote="BLE unavailable";return false;}
   NimBLEScan* s=NimBLEDevice::getScan();s->clearResults();s->setActiveScan(false);s->setMaxResults(SCAN_CAP);
   // BLE and Wi-Fi share one radio; short passive slices leave headroom for GPS.
   s->setInterval(120);s->setWindow(45);
   if(!s->start(2200,false,true)){scanState=SCAN_FAILED;scanNote="BLE scan failed";return false;}
   scanState=BLE_SCAN;scanNote="Listening for BLE adverts";
 }else{
   WiFi.scanDelete();int n=WiFi.scanNetworks(true,true,true,110);
   if(n==WIFI_SCAN_FAILED){scanState=SCAN_FAILED;scanNote="Wi-Fi scan failed";return false;}
   scanState=WIFI_SCAN;scanNote="Passive Wi-Fi sweep";
 }
 return true;
}
void recordSurvey(bool ok,int total,int sum,int peak,const uint16_t* channels=nullptr){
 if(!surveyInFlight)return;surveyInFlight=false;
 if(surveyCount>=SURVEY_CAP){surveyActive=false;return;}
 unsigned index=surveyCount;
 SurveySample& v=surveySamples[surveyCount++];v={};v.elapsed_ms=millis()-surveyStarted;v.ble=scanIsBle;v.ok=ok;v.count=total>0?total:0;v.average_dbm=total>0?sum/total:0;v.peak_dbm=total>0?peak:0;
 if(channels)for(int i=0;i<14;i++)v.channels[i]=channels[i];
 if(ok){for(int i=0;i<workCount;i++){if(surveyDetailCount<SURVEY_DETAIL_CAP)surveyDetails[surveyDetailCount++]={scanWork[i],uint8_t(index)};else surveyDetailsDropped++;}if(total>workCount)surveyDetailsDropped+=total-workCount;}
 if(surveyCount>=SURVEY_CAP||surveyDetailCount>=SURVEY_DETAIL_CAP)surveyActive=false;
 surveyNextAt=millis()+3500;dirty=true;
}
void cancelScan(){
 if(!scanning()||scanState==SCAN_STOPPING)return;
 if(scanState==BLE_SCAN){NimBLEDevice::getScan()->stop();NimBLEDevice::getScan()->clearResults();}
 else esp_wifi_scan_stop();
 surveyInFlight=false;scanState=SCAN_STOPPING;stopAt=millis();scanNote="Stopping...";dirty=true;
}
void stopSurvey(){surveyActive=false;manualActive=false;surveyInFlight=false;cancelScan();dirty=true;}
bool startSurvey(){if(surveyActive||scanning()||manualActive)return false;surveyCount=surveyDetailCount=surveyDetailsDropped=0;surveyStarted=surveyNextAt=millis();surveyNextBle=false;surveyActive=true;dirty=true;return true;}
bool startManual(bool ble){if(surveyActive||scanning()||manualActive)return false;viewBle=manualBle=ble;scanPage=0;manualNextAt=millis();manualActive=true;dirty=true;return true;}
void stopManual(){manualActive=false;cancelScan();dirty=true;}
void surveyTask(){
 if(scanning())return;
 if(surveyActive&&(int32_t)(millis()-surveyNextAt)>=0){bool ble=surveyNextBle;surveyNextBle=!surveyNextBle;if(!startScan(ble,true)){recordSurvey(false,0,0,0);surveyNextAt=millis()+3500;}}
 else if(manualActive&&(int32_t)(millis()-manualNextAt)>=0){if(!startScan(manualBle)){manualActive=false;dirty=true;}}
}
void finishScan(){
 RadioObservation* dest=scanIsBle?bleResults:wifiResults;
 memcpy(dest,scanWork,workCount*sizeof(RadioObservation));
 if(scanIsBle)bleCount=workCount;else wifiCount=workCount;
 if(viewBle==scanIsBle&&scanPage*4>=workCount)scanPage=0;
 scanState=SCAN_COMPLETE;manualNextAt=millis()+3500;dirty=true;
}
void scanTask(){
 if(scanState==SCAN_STOPPING){
   if(millis()-stopAt<700)return;
   if(!scanIsBle)WiFi.scanDelete();scanState=IDLE;scanNote="Stopped - results kept";dirty=true;return;
 }
 if(scanning()&&millis()-scanStarted>15000){recordSurvey(false,0,0,0);manualActive=false;cancelScan();return;}
 if(scanState==WIFI_SCAN){int n=WiFi.scanComplete();if(n==WIFI_SCAN_RUNNING)return;
   if(n<0){scanState=SCAN_FAILED;scanNote="Wi-Fi scan failed";recordSurvey(false,0,0,0);manualActive=false;}else{
     int sum=0,peak=-127;uint16_t channels[14]={};for(int i=0;i<n;i++){int r=boundedRssi(WiFi.RSSI(i)),ch=WiFi.channel(i);sum+=r;peak=max(peak,r);if(ch>=1&&ch<=14)channels[ch-1]++;auto v=makeObservation(WiFi.SSID(i),r,false);v.channel=ch;v.auth=WiFi.encryptionType(i);addNetwork(v);}
     memcpy(latestWifiChannels,channels,sizeof channels);recordSurvey(true,n,sum,peak,channels);finishScan();
     scanNote=String(n)+" Wi-Fi observations";
   }WiFi.scanDelete();dirty=true;
 }else if(scanState==BLE_SCAN){NimBLEScan* s=NimBLEDevice::getScan();if(s->isScanning())return;
   NimBLEScanResults res=s->getResults();int n=res.getCount();
   int sum=0,peak=-127,observed=0;for(int i=0;i<n;i++){const NimBLEAdvertisedDevice* dev=res.getDevice(i);if(dev){int r=boundedRssi(dev->getRSSI());sum+=r;peak=max(peak,r);observed++;auto v=makeObservation(String(dev->getName().c_str()),r,true);v.services=dev->getServiceUUIDCount();v.connectable=dev->isConnectable();v.hasAppearance=dev->haveAppearance();if(v.hasAppearance)v.appearance=dev->getAppearance();v.hasTxPower=dev->haveTXPower();if(v.hasTxPower)v.txPower=dev->getTXPower();addNetwork(v);}}
   recordSurvey(true,observed,sum,peak);finishScan();s->clearResults();scanNote=String(n)+" BLE observations";dirty=true;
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
 label(d,live()?"GPS LIVE":(!phoneGpsOn?"GPS OFF":(freshFix(gps.valid,millis(),gps.received,GPS_STALE_MS)&&gps.accuracy>GPS_RIDE_ACCURACY_M?"LOW ACC":"GPS WAIT")),225,15,1,live()?GOOD:WARN);
 d.drawFastHLine(0,26,320,th().line);
}
template<class D> void footer(D&d,const char* right=""){d.fillRect(0,215,320,25,th().panel);d.drawFastHLine(0,215,320,th().line);
 label(d,screen==HOME?"SPIDEY / V2.3":"< HOME",9,223,1,th().text);label(d,trimText(right,29),128,223,1);}
template<class D> void gauge(D&d,int cx,int cy,int radius,float value){
 float maxVal=miles?40:60;int active=constrain((int)(value/maxVal*40),0,40);
 for(int i=0;i<41;i++){
   float a=(135+i*270.0/40)*DEG_TO_RAD;int x=cx+cos(a)*radius,y=cy+sin(a)*radius;
   int x2=cx+cos(a)*(radius-5),y2=cy+sin(a)*(radius-5);
   uint16_t col=i<=active&&value>0?th().accent:th().line;
   d.drawLine(x,y,x2,y2,col);d.drawLine(x+1,y,x2+1,y2,col);
 }
 center(d,speedLive()?String(value,1):"--.-",cx,cy-19,4);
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
 String values[]={speedLive()?String(units(speedKmh()),1)+" "+speedUnit():"Waiting for GPS",hms(timerValue()),String(routeCount)+" route pts",surveyActive?"Survey active":scanning()?"Scanning...":"Scan nearby",th().name,"ESP32 / CYD"};
 const char* marks[]={"SPD","TMR","GPS","RF","CFG","SYS"};
 for(int i=0;i<6;i++){int x=8+(i%2)*156,y=48+(i/2)*54;card(d,x,y,148,48);d.fillRoundRect(x+7,y+7,30,34,5,th().bg);center(d,marks[i],x+22,y+19,1,th().accent);label(d,names[i],x+44,y+6,2,th().text);label(d,trimText(values[i],17),x+44,y+29,1);}
 footer(d,phoneOnline()?"PHONE ONLINE":WiFi.softAPgetStationNum()?"WIFI / START APP":apReady?"AWAITING PHONE":"AP OFFLINE");
 if(labEnabled){d.fillRoundRect(246,218,68,19,5,th().accent);center(d,"LAB >",280,224,1,th().bg);}
}
template<class D> void speedScreen(D&d){
 header(d,"SPEEDOMETER");card(d,8,35,190,173);gauge(d,103,112,65,units(speedKmh()));
 center(d,speedLive()?(gps.reportedSpeed?"GNSS REPORTED SPEED":"POSITION ESTIMATE"):live()?"SPEED UNCERTAIN":freshFix(gps.valid,millis(),gps.received,GPS_STALE_MS)&&gps.accuracy>GPS_RIDE_ACCURACY_M?"LOW ACCURACY":phoneOnline()?"WAITING FOR GPS":"START PHONE APP",103,183,1,live()?GOOD:WARN);
 stat(d,"MAX",String(units(maxKmh),1),speedUnit(),205,35,107,53);
 stat(d,"AVERAGE",String(units(avgKmh()),1),speedUnit(),205,94,107,53);
 stat(d,"DISTANCE",String(units(tripKm),2),distUnit(),205,153,107,55);
 footer(d,gps.valid?("FIX "+String((millis()-gps.received)/1000)+"s / "+String(gps.accuracy,1)+"m").c_str():"WAIT FOR PHONE GPS");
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
 header(d,"SIGNAL RADAR");
 button(d,"WI-FI",8,34,72,31,!viewBle);button(d,"BLE",85,34,72,31,viewBle);button(d,(manualActive||surveyActive||scanning())?"STOP":"START",162,34,72,31,manualActive||surveyActive||scanning());button(d,"SURVEY",239,34,73,31,surveyActive);
 String note=surveyActive?String("SURVEY ")+surveyCount+"/"+SURVEY_CAP+" / "+surveyDetailCount+" rows":manualActive?String("AUTO ")+(manualBle?"BLE":"WI-FI")+" / "+scanNote:scanNote;
 label(d,trimText(note,49),10,72,1,scanning()?WARN:th().muted);
 int count=resultCount();
 if(!count)center(d,scanning()?"SCANNING...":"NO RESULTS",160,127,2,th().muted);
 else for(int i=0;i<4&&scanPage*4+i<count;i++){auto &n=results()[scanPage*4+i];int y=87+i*30;
   d.fillRoundRect(8,y,304,27,4,th().panel);label(d,trimText(n.name,29),15,y+3,1,th().text);
   label(d,String(n.rssi)+" dBm",248,y+3,1,n.rssi>-65?GOOD:WARN);
   label(d,n.ble?String("BLE / ")+(n.connectable?"connectable":"advert only"):String("CH ")+n.channel+" / "+authLabel(n.auth),15,y+15,1,th().muted);label(d,">",298,y+15,1,th().accent);}
 footer(d,surveyDetailCount?("JSON "+String(surveyDetailCount)+" rows").c_str():"TAP ROW FOR DETAILS");
 if(count>4){d.fillRect(110,216,210,24,th().panel);label(d,"< PREV",119,224,1,th().text);label(d,String(scanPage+1)+"/"+String((count+3)/4),186,224,1);label(d,"NEXT >",264,224,1,th().text);}
}
template<class D> void radioDetail(D&d){
 header(d,"RADIO DETAILS");auto &n=selectedRadio;card(d,8,35,304,174);
 label(d,n.ble?"BLE ADVERTISEMENT":"WI-FI ACCESS POINT",16,45,1,th().accent);
 label(d,trimText(n.name,28),16,60,2,th().text);
 label(d,"SIGNAL",16,87,1);label(d,String(n.rssi)+" dBm",147,83,2,th().text);
 if(n.ble){
   label(d,"CONNECTABLE",16,112,1);label(d,n.connectable?"Yes":"No",147,112,1,th().text);
   label(d,"SERVICE COUNT",16,130,1);label(d,String(n.services),147,130,1,th().text);
   label(d,"APPEARANCE",16,148,1);label(d,n.hasAppearance?String(n.appearance):"Not advertised",147,148,1,th().text);
   label(d,"TX POWER",16,166,1);label(d,n.hasTxPower?String(n.txPower)+" dBm":"Not advertised",147,166,1,th().text);
   label(d,"Security not verifiable from advert",16,190,1,WARN);
 }else{
   label(d,"CHANNEL / BAND",16,112,1);label(d,String(n.channel)+" / 2.4 GHz",147,112,1,th().text);
   label(d,"SECURITY",16,133,1);label(d,authLabel(n.auth),147,133,1,th().text);
   label(d,securityNote(n.auth),16,159,1,WARN);
   label(d,"No packets or credentials collected",16,190,1,th().muted);
 }
 d.fillRect(0,215,320,25,th().panel);label(d,"< RESULTS",9,223,1,th().text);label(d,"PASSIVE METADATA",155,223,1);
}
template<class D> void settings(D&d){
 header(d,"SETTINGS");
 label(d,"COLOR THEME",10,36,1);
 for(int i=0;i<4;i++){int x=8+i*78;card(d,x,50,72,42);d.fillCircle(x+36,63,7,themes[i].accent);center(d,themes[i].name,x+36,77,1,themeIndex==i?th().accent:th().text);if(themeIndex==i)d.drawRoundRect(x,50,72,42,8,th().accent);}
 button(d,miles?"Units: MPH":"Units: KM/H",8,99,148,34);button(d,animations?"Motion: ON":"Motion: OFF",164,99,148,34);
 button(d,"RESET TRIP",8,142,148,34);button(d,"REBOOT",164,142,148,34);
 button(d,labEnabled?"LAB: ON":"LAB: OFF",8,183,148,27,labEnabled);
 label(d,phoneOnline()?(internetKnown?(phoneInternet?"INTERNET ONLINE":"INTERNET OFFLINE"):"INTERNET UNKNOWN"):"PHONE LINK OFF",166,187,1,phoneOnline()?GOOD:WARN);label(d,"192.168.4.1",166,200,1);
 footer(d,"");
}
template<class D> void labEnableScreen(D&d){
 header(d,"SECURITY LAB");center(d,"Enable lab mode?",160,47,4);
 center(d,"Local device checks and offline exercises",160,91,1,th().muted);
 center(d,"No disruptive radio traffic is transmitted.",160,113,1,WARN);
 center(d,"Mode resets when the ESP32 restarts.",160,132,1,th().muted);
 button(d,"CANCEL",10,161,148,36);button(d,"ENABLE",162,161,148,36,true);footer(d,"");
}
template<class D> void labScreen(D&d){
 header(d,"SECURITY LAB");
 if(!labEnabled){center(d,"Enable in Settings",160,108,2,WARN);footer(d,"");return;}
 button(d,"SELF TEST",8,34,148,33,true);button(d,"EXERCISES",164,34,148,33);
 for(unsigned i=0;i<LAB_TEST_COUNT;i++){int y=75+i*16;
   label(d,labNames[i],10,y,1,th().text);label(d,labRan?(labChecks[i]?"PASS":"FAIL"):"--",258,y,1,labRan?(labChecks[i]?GOOD:WARN):th().muted);
 }
 label(d,defaultApPassword()?"Default Wi-Fi key: change it":"Custom Wi-Fi key configured",10,176,1,defaultApPassword()?WARN:GOOD);
 label(d,"HTTP API: AP trust only",10,192,1,WARN);
 footer(d,labRan?("LOCAL CHECKS "+String(labPassCount())+"/"+LAB_TEST_COUNT).c_str():"TAP SELF TEST");
}
template<class D> void labScenarioScreen(D&d){
 header(d,"LAB EXERCISES");
 label(d,"SIMULATION ONLY",12,39,1,WARN);center(d,labScenarioNames[labScenario],160,57,2,th().text);
 card(d,8,83,304,87);
 for(int i=0;i<3;i++)label(d,labScenarioEvents[labScenario][i],17,91+i*23,1,th().text);
 label(d,labScenarioAdvice[labScenario],10,179,1,th().accent);
 button(d,"PREV",8,194,148,19);button(d,"NEXT",164,194,148,19);
 d.fillRect(0,215,320,25,th().panel);label(d,"< LAB",9,223,1,th().text);label(d,"SYNTHETIC EVENTS",155,223,1);
}
template<class D> void about(D&d){
 header(d,"ABOUT");emblem(d,160,72,29,th().accent);center(d,"SPIDEY OS",160,106,4);
 center(d,"V2.3 / CYD EDITION",160,139,2,th().accent);
 center(d,"Created by Noorzzz / Hiddie",160,166,2);
 center(d,"ESP32  |  ILI9341  |  320 x 240",160,189,1,th().muted);footer(d,"");
}
template<class D> void surveyConfirm(D&d){header(d,"NEW SURVEY");center(d,"Replace saved survey?",160,67,4);center(d,"Export current JSON before replacing.",160,113,1,WARN);button(d,"CANCEL",12,155,143,42);button(d,"START NEW",165,155,143,42,true);footer(d,"");}
template<class D> void confirm(D&d){
 header(d,confirmReset?"RESET RIDE":"RESTART");center(d,confirmReset?"Reset current ride?":"Restart SPIDEY OS?",160,73,4);center(d,confirmReset?"The SD log will be kept.":"Current ride and timer state will reset.",160,122,1,th().muted);
 button(d,"CANCEL",12,155,143,42);button(d,confirmReset?"RESET":"REBOOT",165,155,143,42,true);footer(d,"");
}
template<class D> void drawScreen(D&d){
 switch(screen){case HOME:home(d);break;case SPEED:speedScreen(d);break;case TIMER:timerScreen(d);break;case MAP:mapScreen(d);break;case SCANNER:scanScreen(d);break;case SETTINGS:settings(d);break;case ABOUT:about(d);break;case CONFIRM:confirm(d);break;case RADIO_DETAIL:radioDetail(d);break;case SURVEY_CONFIRM:surveyConfirm(d);break;case LAB:labScreen(d);break;case LAB_ENABLE:labEnableScreen(d);break;case LAB_SCENARIO:labScenarioScreen(d);break;}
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
 center(tft,"SPIDEY OS",160,114,4);center(tft,"CYD EDITION / V2.3",160,143,1,th().muted);
 bootStage("Display online",10);
}
void go(Screen next){screen=next;dirty=true;}
void touchTask(){
 int x=0,y=0;bool down=touch.point(x,y);if(!down){pressed=false;return;}if(pressed)return;pressed=true;
 if(screen!=HOME&&y>=215&&x<110){go(screen==RADIO_DETAIL||screen==SURVEY_CONFIRM?SCANNER:screen==LAB_SCENARIO?LAB:screen==LAB_ENABLE?SETTINGS:HOME);return;}
 switch(screen){
 case HOME:if(labEnabled&&y>=215&&x>=236){go(LAB);break;}if(y>=48&&y<210){int row=(y-48)/54;if(row<3){Screen scenes[]={SPEED,TIMER,MAP,SCANNER,SETTINGS,ABOUT};go(scenes[row*2+(x>=160)]);}}break;
 case TIMER:
   if(y>=34&&y<64){bool next=x>=160;if(next!=countdown){countdown=next;resetTimer();}}
   else if(y>=154&&y<185){if(x<110)timerToggle();else if(x<210)resetTimer();else if(countdown){if(!swRunning){timerDuration=min(timerDuration+60000UL,99UL*60000);resetTimer();}}else if(swRunning){laps++;lapMs=elapsed();dirty=true;}}
   else if(countdown&&y>=187&&y<211&&x<110&&!swRunning){timerDuration=max(60000UL,timerDuration-60000UL);resetTimer();}
   break;
 case SCANNER:
   if(y>=34&&y<65){if(x<160){viewBle=x>=83;scanPage=0;dirty=true;}else if(x<237){if(surveyActive||manualActive||scanning())stopSurvey();else startManual(viewBle);}else if(!surveyActive&&!manualActive&&!scanning()){if(surveyCount)go(SURVEY_CONFIRM);else startSurvey();}}
   else if(y>=87&&y<207){int row=(y-87)/30,index=scanPage*4+row;if(index<resultCount()){selectedRadio=results()[index];go(RADIO_DETAIL);}}
   else if(y>=215&&resultCount()>4){if(x<230)scanPage=max(0,scanPage-1);else scanPage=min((resultCount()-1)/4,scanPage+1);dirty=true;}break;
 case SURVEY_CONFIRM:if(y>=155&&y<198){if(x>=160)startSurvey();go(SCANNER);}break;
 case SETTINGS:
   if(y>=50&&y<92){themeIndex=constrain((x-8)/78,0,3);saveSettings();}
   else if(y>=99&&y<133){if(x<160)miles=!miles;else animations=!animations;saveSettings();}
   else if(y>=142&&y<176){confirmReset=x<160;go(CONFIRM);}
   else if(y>=183&&y<211&&x<160){if(labEnabled)setLabMode(false);else go(LAB_ENABLE);}break;
 case LAB_ENABLE:if(y>=161&&y<197){if(x>=160){setLabMode(true);go(LAB);}else go(SETTINGS);}break;
 case LAB:if(labEnabled&&y>=34&&y<67){if(x<160)runLabChecks();else go(LAB_SCENARIO);}break;
 case LAB_SCENARIO:if(labEnabled&&y>=194&&y<213){labScenario=(labScenario+(x<160?2:1))%3;dirty=true;}break;
 case CONFIRM:if(y>=155&&y<198){if(x<160)go(SETTINGS);else if(confirmReset){resetTrip();go(SETTINGS);}else{rebootPending=true;rebootAt=millis();}}break;
 default:break;
 }
}

void reply(int code,const char* body){http.send(code,"application/json",body);}
void gpsPost(){
 JsonDocument d;if(!http.hasArg("plain")||!parseObject(http.arg("plain"),d,1024)){reply(400,"{\"ok\":false,\"error\":\"invalid JSON\"}");return;}
 updatePhone(d);phoneGpsOn=true;
 if(!acceptFix(d)){fixesRejected++;reply(422,"{\"ok\":false,\"error\":\"invalid, stale or duplicate GPS fix\"}");return;}
 fixesReceived++;reply(200,"{\"ok\":true}");
}
void statusGet(){
 JsonDocument d;d["version"]="2.3";d["lab_enabled"]=labEnabled;d["gps"]=live();d["gps_state"]=gpsState();d["gps_age_ms"]=gps.valid?millis()-gps.received:0;d["speed_valid"]=speedLive();d["raw_speed_kmh"]=gps.rawSpeed*3.6;d["speed_accuracy"]=gps.speedAccuracy;d["speed_source"]=gps.reportedSpeed?"gnss":"position";d["fixes_received"]=fixesReceived;d["fixes_rejected"]=fixesRejected;d["provider_state"]=providerState;d["satellites"]=satellites;
 d["phone_online"]=phoneOnline();d["phone_connected"]=WiFi.softAPgetStationNum()>0;d["phone_gps_on"]=phoneGpsOn&&phoneOnline();d["internet_known"]=internetKnown&&phoneOnline();d["phone_internet"]=phoneInternet&&phoneOnline();d["survey_active"]=surveyActive;d["survey_count"]=surveyCount;d["survey_detail_count"]=surveyDetailCount;d["survey_detail_dropped"]=surveyDetailsDropped;d["manual_active"]=manualActive;d["embedded_ui"]=true;d["display_width"]=tft.width();d["display_height"]=tft.height();d["has_fix"]=gps.valid;d["speed_kmh"]=speedKmh();d["lat"]=gps.lat;d["lon"]=gps.lon;d["accuracy"]=gps.accuracy;
 d["trip_km"]=tripKm;d["max_kmh"]=maxKmh;d["avg_kmh"]=avgKmh();d["trip_ms"]=millis()-tripStart;
 d["sd"]=sdReady;d["fs"]=fsReady;d["ap"]=apReady;d["ble"]=bleReady;d["clients"]=WiFi.softAPgetStationNum();d["heap"]=ESP.getFreeHeap();d["theme"]=themeIndex;d["miles"]=miles;d["motion"]=animations;
 d["timer_ms"]=timerValue();d["timer_running"]=swRunning;d["countdown"]=countdown;d["timer_duration"]=timerDuration;d["laps"]=laps;d["lap_ms"]=lapMs;
 String s;serializeJson(d,s);http.send(200,"application/json",s);
}
void phonePost(){
 JsonDocument d;if(!http.hasArg("plain")||!parseObject(http.arg("plain"),d,512)){reply(400,"{\"error\":\"invalid heartbeat\"}");return;}
 updatePhone(d);
 reply(200,"{\"ok\":true}");
}
void observationJson(JsonObject o,const RadioObservation& n){
 o["name"]=n.name;o["rssi"]=n.rssi;o["kind"]=n.ble?"ble":"wifi";
 if(n.ble){o["address"]="BLE advert";o["connectable"]=n.connectable;o["service_count"]=n.services;if(n.hasAppearance)o["appearance"]=n.appearance;if(n.hasTxPower)o["tx_power_dbm"]=n.txPower;o["security"]="Unknown from advertisement";}
 else{o["address"]=String("CH ")+n.channel;o["channel"]=n.channel;o["security"]=authLabel(n.auth);o["security_note"]=securityNote(n.auth);}
}
// Stream each small JSON object rather than allocating a large document in ESP32 RAM.
void surveyGet(){
 http.setContentLength(CONTENT_LENGTH_UNKNOWN);http.send(200,"application/json","");
 String head=String("{\"schema\":\"spidey.radio-survey.v2\",\"active\":")+(surveyActive?"true":"false")+",\"count\":"+surveyCount+",\"capacity\":"+SURVEY_CAP+",\"detail_count\":"+surveyDetailCount+",\"detail_capacity\":"+SURVEY_DETAIL_CAP+",\"detail_dropped\":"+surveyDetailsDropped+",\"samples\":[";
 http.sendContent(head);
 for(unsigned i=0;i<surveyCount;i++){const auto& v=surveySamples[i];JsonDocument d;JsonObject o=d.to<JsonObject>();o["elapsed_ms"]=v.elapsed_ms;o["kind"]=v.ble?"ble":"wifi";o["ok"]=v.ok;o["observations"]=v.count;if(v.count){o["average_dbm"]=v.average_dbm;o["peak_dbm"]=v.peak_dbm;}if(!v.ble){JsonArray chans=o["channels_1_to_14"].to<JsonArray>();for(int c=0;c<14;c++)chans.add(v.channels[c]);}String part;if(i)part=",";serializeJson(d,part);http.sendContent(part);}
 http.sendContent("],\"observed_devices\":[");
 for(unsigned i=0;i<surveyDetailCount;i++){JsonDocument d;JsonObject o=d.to<JsonObject>();o["sample"]=surveyDetails[i].sample;observationJson(o,surveyDetails[i].radio);String part;if(i)part=",";serializeJson(d,part);http.sendContent(part);}
 http.sendContent("],\"scope\":\"passive advertisement metadata; no hardware identifiers, payloads or location association\"}");http.sendContent("");
}
void routeGet(){JsonDocument d;JsonArray arr=d["points"].to<JsonArray>();for(int i=0;i<routeCount;i++){auto p=pointAt(i);JsonArray row=arr.add<JsonArray>();row.add(p.lat);row.add(p.lon);}String s;serializeJson(d,s);http.send(200,"application/json",s);}
void scanGet(){
 JsonDocument d;d["scanning"]=scanning();d["kind"]=scanIsBle?"ble":"wifi";d["message"]=scanNote;d["manual_active"]=manualActive;d["survey_active"]=surveyActive;
 auto wifi=d["wifi"].to<JsonArray>();auto ble=d["ble"].to<JsonArray>();
 for(int i=0;i<wifiCount;i++)observationJson(wifi.add<JsonObject>(),wifiResults[i]);
 for(int i=0;i<bleCount;i++)observationJson(ble.add<JsonObject>(),bleResults[i]);
 JsonArray chans=d["channels"].to<JsonArray>();for(int i=0;i<14;i++)chans.add(latestWifiChannels[i]);
 String s;serializeJson(d,s);http.send(200,"application/json",s);
}
void labGet(){
 if(!labEnabled){reply(403,"{\"error\":\"Security Lab is disabled\"}");return;}
 JsonDocument d;d["schema"]="spidey.lab-report.v1";d["scope"]="local device validation only";d["ran"]=labRan;d["uptime_ms"]=labTestAt;
 JsonArray checks=d["checks"].to<JsonArray>();for(unsigned i=0;i<LAB_TEST_COUNT;i++){JsonObject o=checks.add<JsonObject>();o["name"]=labNames[i];o["status"]=labRan?(labChecks[i]?"pass":"fail"):"not_run";}
 JsonArray findings=d["findings"].to<JsonArray>();
 JsonObject key=findings.add<JsonObject>();key["name"]="Access point passphrase";key["status"]=defaultApPassword()?"warning":"info";key["detail"]=defaultApPassword()?"Default passphrase configured; change it before shared use.":"Customized passphrase configured; strength not verified.";
 JsonObject trust=findings.add<JsonObject>();trust["name"]="HTTP trust boundary";trust["status"]="warning";trust["detail"]="Local API relies on Wi-Fi access; it has no per-request application authentication or TLS.";
 String out;serializeJson(d,out);http.send(200,"application/json",out);
}
void controlPost(){
 JsonDocument d;if(!http.hasArg("plain")||!parseObject(http.arg("plain"),d,1024)){reply(400,"{\"error\":\"invalid JSON or body size\"}");return;}
 String action=d["action"]|"";
 if(!knownAction(action.c_str())){reply(400,"{\"error\":\"unknown action\"}");return;}
 if(action=="lab_mode"){if(!d["enabled"].is<bool>()){reply(400,"{\"error\":\"enabled must be boolean\"}");return;}setLabMode(d["enabled"].as<bool>());}
 else if(action=="lab_selftest"){if(!labEnabled){reply(403,"{\"error\":\"Security Lab is disabled\"}");return;}runLabChecks();}
 else if(action=="reset_trip")resetTrip();else if(action=="timer_toggle")timerToggle();else if(action=="timer_reset")resetTimer();else if(action=="timer_mode"){countdown=d["countdown"]|false;resetTimer();}
 else if(action=="timer_duration"){if(swRunning){reply(409,"{\"error\":\"pause timer first\"}");return;}timerDuration=constrain(d["minutes"]|5,1,99)*60000UL;resetTimer();}
 else if(action=="lap"){if(swRunning&&!countdown){laps++;lapMs=elapsed();dirty=true;}}
 else if(action=="theme"){themeIndex=constrain(d["index"]|0,0,3);saveSettings();}
 else if(action=="units"){miles=d["miles"]|false;saveSettings();}
 else if(action=="motion"){animations=d["enabled"]|true;saveSettings();}
 else if(action=="scan_start"){if(!startManual(String(d["kind"]|"wifi")=="ble")){reply(409,"{\"error\":\"scan busy\"}");return;}}
 else if(action=="scan_stop"){stopSurvey();}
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
 http.on("/api/scan",HTTP_GET,scanGet);http.on("/api/scan",HTTP_POST,[]{if(startManual(http.arg("kind")=="ble"))reply(202,"{\"scan\":\"started\"}");else reply(409,"{\"error\":\"scan busy or unavailable\"}");});
 http.on("/api/control",HTTP_POST,controlPost);http.on("/api/lab",HTTP_GET,labGet);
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
