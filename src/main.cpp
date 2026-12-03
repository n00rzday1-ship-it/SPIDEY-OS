#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <SD.h>
#include <LittleFS.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include "config.h"

TFT_eSPI tft;
SPIClass touchBus(VSPI);
XPT2046_Touchscreen touch(TOUCH_CS, TOUCH_IRQ);
WebServer http(80);
Preferences prefs;
NimBLEScan *bleScanner=nullptr;
int lastBleCount=0;
struct TrackPoint{double lat,lon;};
TrackPoint trackPoints[80];uint8_t trackCount=0;
static const uint16_t BG=0x0000,PANEL=0x0841,RED=0xF986,GREEN=0x07E0,BLUE=0x25BF,AMBER=0xFE00,WHITE=0xFFFF,GREY=0x7BEF;
enum Screen{MENU,SPEED,TIMER,MAP,SCANNER,ABOUT}; Screen screen=MENU;
struct Fix{double lat=0,lon=0,alt=0;float speed=0,accuracy=999;uint32_t received=0;bool valid=false;}gps;
double tripKm=0,maxKmh=0,avgKmh=0,prevLat=0,prevLon=0;uint32_t tripStart=0,prevFix=0,swStart=0,swElapsed=0;bool swRunning=false,sdReady=false,fsReady=false;
// Draw the user's SPIDEY-OS boot artwork from /spidey.bmp on the CYD microSD card.
// Expected format: uncompressed 24-bit BMP, 320x240, landscape.
static uint16_t bmp16(File &f){uint16_t v=f.read();v|=(uint16_t)f.read()<<8;return v;}
static uint32_t bmp32(File &f){uint32_t v=f.read();v|=(uint32_t)f.read()<<8;v|=(uint32_t)f.read()<<16;v|=(uint32_t)f.read()<<24;return v;}
bool drawBootBmp(){
  if(!sdReady)return false;
  File f=SD.open("/spidey.bmp",FILE_READ);if(!f)return false;
  if(f.read()!='B'||f.read()!='M'){f.close();return false;}
  (void)bmp32(f);(void)bmp32(f);uint32_t offset=bmp32(f);uint32_t dib=bmp32(f);
  if(dib<40){f.close();return false;}
  int32_t w=(int32_t)bmp32(f),h=(int32_t)bmp32(f);uint16_t planes=bmp16(f),bits=bmp16(f);uint32_t compression=bmp32(f);
  if(w!=320||h==0||abs(h)!=240||planes!=1||bits!=24||compression!=0){f.close();return false;}
  f.seek(offset);const uint32_t rowBytes=((uint32_t)w*3+3)&~3;uint8_t raw[960];uint16_t row[320];
  for(int y=0;y<240;y++){
    int srcY=h>0?(239-y):y; if(!f.seek(offset+(uint32_t)srcY*rowBytes)){f.close();return false;}
    if(f.read(raw,rowBytes)!=rowBytes){f.close();return false;}
    for(int x=0;x<320;x++){uint8_t b=raw[x*3],g=raw[x*3+1],r=raw[x*3+2];row[x]=((r&0xF8)<<8)|((g&0xFC)<<3)|(b>>3);}
    tft.pushImage(0,y,320,1,row);
  }
  f.close();return true;
}
void drawBootLogo(){tft.fillScreen(BG);const int x[]={160,132,112,123,98,128,118,151,160,169,202,192,222,197,208,188};const int y[]={10,34,25,48,62,68,94,80,108,80,94,68,62,48,25,34};for(int i=0;i<16;i++)tft.drawLine(x[i],y[i],x[(i+1)%16],y[(i+1)%16],RED);tft.drawLine(160,18,143,48,GREY);tft.drawLine(143,48,160,41,GREY);tft.drawLine(160,41,177,48,GREY);tft.drawLine(177,48,160,18,GREY);tft.drawLine(143,48,151,84,GREY);tft.drawLine(151,84,160,65,GREY);tft.drawLine(160,65,169,84,GREY);tft.drawLine(169,84,177,48,GREY);tft.drawCentreString("SPIDEY OS",160,126,4);tft.setTextColor(RED,BG);tft.drawCentreString("V2 // SYSTEM BOOT",160,165,2);tft.drawRect(35,194,250,8,GREY);for(int i=0;i<240;i+=8){tft.fillRect(40,196,i,4,RED);delay(8);}}
double haversine(double a,double b,double c,double d){const double R=6371000.0,rad=0.017453292519943295;double p=(c-a)*rad,q=(d-b)*rad;double x=sin(p/2)*sin(p/2)+cos(a*rad)*cos(c*rad)*sin(q/2)*sin(q/2);return 2*R*atan2(sqrt(x),sqrt(1-x));}
String hms(uint32_t ms){uint32_t s=ms/1000;char b[16];snprintf(b,sizeof(b),"%02lu:%02lu:%02lu",(unsigned long)(s/3600),(unsigned long)((s/60)%60),(unsigned long)(s%60));return String(b);}
float speedKmh(){return gps.valid&&millis()-gps.received<GPS_STALE_MS?gps.speed*3.6f:0;}
void acceptFix(JsonDocument&d){double lat=d["lat"]|0.0,lon=d["lon"]|0.0;float acc=d["accuracy"]|999.0f,spd=d["speed"]|-1.0f;if(lat < -90||lat>90||lon < -180||lon>180||acc>GPS_MAX_ACCURACY_M)return;uint32_t now=millis();if(gps.valid&&now>prevFix){double step=haversine(prevLat,prevLon,lat,lon);if(step>=GPS_MIN_STEP_M&&step<150){tripKm+=step/1000.0;if(trackCount<80)trackPoints[trackCount++]={lat,lon};else{for(int i=1;i<80;i++)trackPoints[i-1]=trackPoints[i];trackPoints[79]={lat,lon};}}}else if(!gps.valid){trackPoints[trackCount++]={lat,lon};}gps.lat=lat;gps.lon=lon;gps.alt=d["altitude"]|0.0;gps.accuracy=acc;gps.received=now;gps.valid=true;if(spd>=0)gps.speed=constrain(spd,0.0f,45.0f);else if(prevFix&&now>prevFix)gps.speed=haversine(prevLat,prevLon,lat,lon)/((now-prevFix)/1000.0);{const double currentKmh=static_cast<double>(gps.speed)*3.6;if(currentKmh>maxKmh)maxKmh=currentKmh;}prevLat=lat;prevLon=lon;prevFix=now;avgKmh=(now-tripStart)>10000?tripKm/((now-tripStart)/3600000.0):0;if(sdReady){File f=SD.open("/tracks.csv",FILE_APPEND);if(f){f.printf("%lu,%.7f,%.7f,%.2f,%.1f\n",(unsigned long)now,lat,lon,gps.speed*3.6f,acc);f.close();}}}
void header(){tft.fillRect(0,0,320,25,BG);tft.drawFastHLine(0,24,320,RED);tft.setTextColor(RED,BG);tft.drawCentreString("SPIDEY OS",160,5,2);tft.setTextColor(BLUE,BG);tft.drawString("BLE",4,6,1);tft.setTextColor(GREEN,BG);tft.drawRightString("AP",316,6,1);}
void menu(){tft.fillScreen(BG);header();tft.setTextColor(WHITE,BG);tft.drawString("NAVIGATION",10,32,2);const char*l[]={"SPEEDOMETER","STOPWATCH / TIMER","GPS MAP TRACKER","RF / BLE SCANNER","ABOUT SPIDEY"};for(int i=0;i<5;i++){int y=56+i*34;tft.fillRoundRect(8,y,304,29,PANEL,4);tft.fillRect(8,y,3,29,RED);tft.setTextColor(WHITE,PANEL);tft.drawString(l[i],18,y+7,2);}}
void speedScreen(){tft.fillScreen(BG);header();float v=speedKmh();uint16_t c=v>40?RED:v>25?AMBER:WHITE;tft.setTextColor(c,BG);tft.drawCentreString(gps.valid?String(v,1):"--.-",125,65,7);tft.setTextColor(GREY,BG);tft.drawCentreString("KM/H",125,130,2);const char*n[]={"MAX","AVG","TRIP"};String val[]={String(maxKmh,1),String(avgKmh,1),String(tripKm,2)};for(int i=0;i<3;i++){int y=45+i*58;tft.fillRoundRect(210,y,102,49,PANEL,4);tft.fillRect(210,y,3,49,RED);tft.setTextColor(GREY,PANEL);tft.drawString(n[i],220,y+5,1);tft.setTextColor(WHITE,PANEL);tft.drawString(val[i],220,y+21,2);}}
void timerScreen(){tft.fillScreen(BG);header();tft.setTextColor(GREEN,BG);tft.drawCentreString(hms(swElapsed+(swRunning?millis()-swStart:0)),160,82,6);uint16_t cs[]={GREEN,AMBER,RED};const char*ls[]={"START","PAUSE","RESET"};for(int i=0;i<3;i++){int x=8+i*104;tft.fillRoundRect(x,170,96,44,cs[i],4);tft.setTextColor(BG,cs[i]);tft.drawCentreString(ls[i],x+48,185,2);}}
void mapScreen(){tft.fillScreen(BG);header();tft.setTextColor(WHITE,BG);tft.drawString("GPS ROUTE PLOT",8,32,2);tft.drawRect(5,55,310,155,GREY);if(!gps.valid||millis()-gps.received>GPS_STALE_MS){tft.setTextColor(AMBER,BG);tft.drawCentreString("WAITING FOR PHONE GPS",160,118,2);}else if(trackCount==0){tft.setTextColor(AMBER,BG);tft.drawCentreString("COLLECTING ROUTE POINTS",160,118,2);}else{double minLat=trackPoints[0].lat,maxLat=minLat,minLon=trackPoints[0].lon,maxLon=minLon;for(int i=1;i<trackCount;i++){minLat=min(minLat,trackPoints[i].lat);maxLat=max(maxLat,trackPoints[i].lat);minLon=min(minLon,trackPoints[i].lon);maxLon=max(maxLon,trackPoints[i].lon);}double dLat=max(0.00001,maxLat-minLat),dLon=max(0.00001,maxLon-minLon);int px0=0,py0=0;for(int i=0;i<trackCount;i++){int px=12+(int)((trackPoints[i].lon-minLon)/dLon*286.0);int py=195-(int)((trackPoints[i].lat-minLat)/dLat*128.0);if(i)tft.drawLine(px0,py0,px,py,RED);px0=px;py0=py;}tft.fillCircle(px0,py0,4,GREEN);tft.setTextColor(GREEN,BG);tft.drawString(String(gps.lat,4)+", "+String(gps.lon,4),8,215,1);tft.setTextColor(GREY,BG);tft.drawRightString("ACC "+String(gps.accuracy,0)+"m",312,215,1);}}
void scanner(){tft.fillScreen(BG);header();tft.setTextColor(WHITE,BG);tft.drawString("PASSIVE RF / BLE",8,36,2);tft.setTextColor(GREY,BG);tft.drawString("Wi-Fi APs: "+String((int)WiFi.scanComplete()<0?0:(int)WiFi.scanComplete()),8,72,2);tft.drawString("BLE seen: "+String(lastBleCount),8,98,2);tft.fillRoundRect(8,160,145,46,RED,4);tft.setTextColor(WHITE,RED);tft.drawCentreString("SCAN WIFI",80,175,2);tft.fillRoundRect(167,160,145,46,BLUE,4);tft.setTextColor(BG,BLUE);tft.drawCentreString("SCAN BLE",240,175,2);}
void about(){tft.fillScreen(BG);header();tft.setTextColor(RED,BG);tft.drawCentreString("SPIDEY OS · VERSION 0.1",160,45,2);tft.setTextColor(WHITE,BG);tft.drawCentreString("DEVELOPED BY Noorzzz",160,82,2);tft.setTextColor(GREY,BG);tft.drawCentreString("ESP32 · TFT · XPT2046 · WiFi + BLE",160,120,2);tft.drawCentreString("© 2026 Noorzzz · SPIDEY PROJECT",160,180,1);tft.fillRoundRect(82,202,156,28,RED,4);tft.setTextColor(WHITE,RED);tft.drawCentreString("REBOOT SYSTEM",160,209,2);}
void render(){switch(screen){case MENU:menu();break;case SPEED:speedScreen();break;case TIMER:timerScreen();break;case MAP:mapScreen();break;case SCANNER:scanner();break;case ABOUT:about();break;}}
void gpsPost(){if(!http.hasArg("plain")){http.send(400,"text/plain","missing JSON");return;}JsonDocument d;if(deserializeJson(d,http.arg("plain"))){http.send(400,"text/plain","invalid JSON");return;}acceptFix(d);http.send(200,"application/json","{\"ok\":true}");}
void statusGet(){JsonDocument d;d["gps"]=gps.valid&&millis()-gps.received<GPS_STALE_MS;d["speed_kmh"]=speedKmh();d["lat"]=gps.lat;d["lon"]=gps.lon;d["accuracy"]=gps.accuracy;d["trip_km"]=tripKm;d["max_kmh"]=maxKmh;String s;serializeJson(d,s);http.send(200,"application/json",s);}
void scanPost(){int state=WiFi.scanComplete();if(state==-1){http.send(202,"application/json","{\"scan\":\"running\"}");return;}WiFi.scanDelete();WiFi.scanNetworks(true,false);http.send(202,"application/json","{\"scan\":\"started\"}");}
void wifiGet(){JsonDocument d;int n=WiFi.scanComplete();d["scanning"]=(n==-1);JsonArray a=d["networks"].to<JsonArray>();if(n>=0){for(int i=0;i<n;i++){JsonObject x=a.add<JsonObject>();x["ssid"]=WiFi.SSID(i);x["bssid"]=WiFi.BSSIDstr(i);x["rssi"]=WiFi.RSSI(i);x["channel"]=WiFi.channel(i);x["secure"]=(WiFi.encryptionType(i)!=WIFI_AUTH_OPEN);} }String s;serializeJson(d,s);http.send(200,"application/json",s);}
void bleGet(){if(!bleScanner){http.send(503,"application/json","{\"error\":\"BLE unavailable\"}");return;}bleScanner->setActiveScan(false);bleScanner->setInterval(100);bleScanner->setWindow(80);NimBLEScanResults results=bleScanner->getResults(3500,false);JsonDocument d;JsonArray a=d["devices"].to<JsonArray>();for(int i=0;i<results.getCount()&&i<40;i++){const NimBLEAdvertisedDevice*dev=results.getDevice(i);if(!dev)continue;JsonObject x=a.add<JsonObject>();x["address"]=dev->getAddress().toString();x["rssi"]=dev->getRSSI();if(dev->haveName())x["name"]=dev->getName();}lastBleCount=results.getCount();d["count"]=lastBleCount;d["mode"]="passive";String s;serializeJson(d,s);http.send(200,"application/json",s);bleScanner->clearResults();}
void touchTask(){if(!touch.touched())return;TS_Point p=touch.getPoint();int x=constrain(map(p.x,TOUCH_X_MIN,TOUCH_X_MAX,0,319),0,319),y=constrain(map(p.y,TOUCH_Y_MIN,TOUCH_Y_MAX,0,239),0,239);if(screen==MENU){if(y>=56&&y<86)screen=SPEED;else if(y<120&&y>=90)screen=TIMER;else if(y<154&&y>=124)screen=MAP;else if(y<190&&y>=158)screen=SCANNER;else if(y>=192)screen=ABOUT;}else if(screen==TIMER&&y>165){if(x<108&&!swRunning){swStart=millis();swRunning=true;}else if(x<212&&swRunning){swElapsed+=millis()-swStart;swRunning=false;}else if(x>=212){swElapsed=0;swRunning=false;}}else if(screen==SCANNER&&y>150&&x<160)scanPost();else if(screen==SCANNER&&y>150&&x>=160){if(bleScanner){NimBLEScanResults r=bleScanner->getResults(3500,false);lastBleCount=r.getCount();bleScanner->clearResults();}scanner();}else if(screen==ABOUT&&y>=195){tft.fillScreen(BG);tft.drawCentreString("REBOOTING SPIDEY OS",160,110,2);delay(250);ESP.restart();}else screen=MENU;render();delay(180);}
void setup(){Serial.begin(115200);pinMode(21,OUTPUT);digitalWrite(21,HIGH);tft.init();tft.setRotation(TFT_ROTATION);tft.fillScreen(BG);sdReady=SD.begin(SD_CS);fsReady=LittleFS.begin(false);if(!drawBootBmp())drawBootLogo();touchBus.begin(TOUCH_CLK,TOUCH_MISO,TOUCH_MOSI,TOUCH_CS);touch.begin(touchBus);touch.setRotation(TFT_ROTATION);if(sdReady&&!SD.exists("/tracks.csv")){File f=SD.open("/tracks.csv",FILE_WRITE);if(f){f.println("ms,lat,lon,speed_kmh,accuracy_m");f.close();}}tripStart=millis();WiFi.mode(WIFI_AP_STA);WiFi.softAP(AP_SSID,AP_PASSWORD);if(fsReady)http.serveStatic("/",LittleFS,"/index.html");else http.on("/",HTTP_GET,[]{http.send(503,"text/plain","SPIDEY companion filesystem not installed");});http.on("/api/gps",HTTP_POST,gpsPost);http.on("/api/status",HTTP_GET,statusGet);http.on("/api/scan",HTTP_POST,scanPost);http.on("/api/wifi",HTTP_GET,wifiGet);http.on("/api/ble",HTTP_GET,bleGet);http.begin();NimBLEDevice::init("SPIDEY_BikeOS");bleScanner=NimBLEDevice::getScan();if(bleScanner){bleScanner->setActiveScan(false);bleScanner->setInterval(100);bleScanner->setWindow(80);}render();}
void loop(){http.handleClient();int n=WiFi.scanComplete();if(n>=0){for(int i=0;i<n;i++)Serial.printf("AP %s %s %ld dBm\n",WiFi.SSID(i).c_str(),WiFi.BSSIDstr(i).c_str(),WiFi.RSSI(i));WiFi.scanDelete();}touchTask();if(screen==SPEED&&millis()%250<15)speedScreen();if(screen==TIMER&&millis()%100<15)timerScreen();if(gps.valid&&millis()-gps.received>GPS_STALE_MS)gps.speed=0;delay(5);}
