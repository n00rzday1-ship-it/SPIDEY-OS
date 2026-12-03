#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <SD.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include "config.h"

TFT_eSPI tft;
XPT2046_Touchscreen touch(TOUCH_CS, TOUCH_IRQ);
WebServer http(80);
Preferences prefs;

static const uint16_t BG=0x0000, PANEL=0x0841, RED=0xF986, GREEN=0x07E0,
 BLUE=0x25BF, AMBER=0xFE00, WHITE=0xFFFF, GREY=0x7BEF;
enum Screen { MENU,SPEED,TIMER,MAP,SCANNER,ABOUT };
Screen screen=MENU;
struct Fix { double lat=0,lon=0,alt=0; float speed=0,accuracy=999; uint32_t received=0; bool valid=false; } gps;
double tripKm=0, maxKmh=0, avgKmh=0,prevLat=0,prevLon=0;
uint32_t tripStart=millis(),prevFix=0,swStart=0,swElapsed=0;
bool swRunning=false,sdReady=false;
String scanRows="";

double haversine(double a,double b,double c,double d){
 const double R=6371000.0,rad=0.017453292519943295;
 double p=(c-a)*rad,q=(d-b)*rad;
 double x=sin(p/2)*sin(p/2)+cos(a*rad)*cos(c*rad)*sin(q/2)*sin(q/2);
 return 2*R*atan2(sqrt(x),sqrt(1-x));
}
String hms(uint32_t ms){uint32_t s=ms/1000;char b[16];snprintf(b,sizeof(b),"%02lu:%02lu:%02lu",(unsigned long)(s/3600),(unsigned long)((s/60)%60),(unsigned long)(s%60));return b;}
float speedKmh(){return gps.valid && millis()-gps.received<GPS_STALE_MS ? gps.speed*3.6f : 0.0f;}
void acceptFix(JsonDocument &d){
 double lat=d["lat"]|0.0,lon=d["lon"]|0.0; float acc=d["accuracy"]|999.0f;
 float spd=d["speed"]| -1.0f;
 if(lat < -90||lat>90||lon < -180||lon>180||acc>GPS_MAX_ACCURACY_M)return;
 uint32_t now=millis();
 if(gps.valid && now-prevFix>0){double step=haversine(prevLat,prevLon,lat,lon); if(step>=GPS_MIN_STEP_M && step<150.0)tripKm+=step/1000.0;}
 gps.lat=lat;gps.lon=lon;gps.alt=d["altitude"]|0.0;gps.accuracy=acc;gps.received=now;gps.valid=true;
 if(spd>=0)gps.speed=constrain(spd,0.0f,45.0f);
 else if(prevFix && now>prevFix)gps.speed=(float)(haversine(prevLat,prevLon,lat,lon)/((now-prevFix)/1000.0));
 if(gps.speed*3.6f>maxKmh)maxKmh=gps.speed*3.6f;
 prevLat=lat;prevLon=lon;prevFix=now;
 avgKmh=(tripStart && (now-tripStart)>10000)?tripKm/((now-tripStart)/3600000.0):0;
 if(sdReady){File f=SD.open("/tracks.csv",FILE_APPEND);if(f){f.printf("%lu,%.7f,%.7f,%.2f,%.1f\n",(unsigned long)millis(),lat,lon,gps.speed*3.6f,acc);f.close();}}
}
void drawHeader(){
 tft.fillRect(0,0,320,25,BG);tft.drawFastHLine(0,24,320,RED);
 tft.setTextColor(RED,BG);tft.drawCentreString("SPIDEY OS",160,5,2);
 tft.setTextColor(BLUE,BG);tft.drawString("BT",5,6,2);
 tft.setTextColor(GREEN,BG);tft.drawRightString(WiFi.softAPgetStationNum()?"WiFi+":"AP",315,6,2);
}
void drawMenu(){
 tft.fillScreen(BG);drawHeader();tft.setTextColor(WHITE,BG);tft.drawString("NAVIGATION",12,34,2);
 const char* labels[]={"SPEEDOMETER","STOPWATCH / TIMER","GPS MAP TRACKER","RF / BLE SCANNER","ABOUT SPIDEY"};
 for(int i=0;i<5;i++){int y=58+i*34;tft.fillRoundRect(8,y,304,28,PANEL,4);tft.fillRect(8,y,3,28,RED);tft.setTextColor(WHITE,PANEL);tft.drawString(labels[i],18,y+7,2);}
 tft.setTextColor(GREY,BG);tft.drawString("Touch a module to open",12,232,1);
}
void drawSpeed(){
 tft.fillScreen(BG);drawHeader();float v=speedKmh();uint16_t c=v>40?RED:(v>25?AMBER:WHITE);
 tft.setTextColor(c,BG);tft.drawCentreString(gps.valid?String(v,1):"--.-",130,66,7);tft.setTextColor(GREY,BG);tft.drawCentreString("KM/H",130,132,2);
 const char* names[]={"MAX","AVG","TRIP"};String vals[]={String(maxKmh,1),String(avgKmh,1),String(tripKm,2)};
 for(int i=0;i<3;i++){int x=208,y=48+i*57;tft.fillRoundRect(x,y,104,48,PANEL,4);tft.fillRect(x,y,3,48,RED);tft.setTextColor(GREY,PANEL);tft.drawString(names[i],x+10,y+5,1);tft.setTextColor(WHITE,PANEL);tft.drawString(vals[i],x+10,y+20,2);}
}
void drawTimer(){tft.fillScreen(BG);drawHeader();uint32_t e=swElapsed+(swRunning?millis()-swStart:0);tft.setTextColor(GREEN,BG);tft.drawCentreString(hms(e),160,85,6);tft.fillRoundRect(10,170,92,45,GREEN,5);tft.fillRoundRect(114,170,92,45,AMBER,5);tft.fillRoundRect(218,170,92,45,RED,5);tft.setTextColor(BG,GREEN);tft.drawCentreString("START",56,185,2);tft.setTextColor(BG,AMBER);tft.drawCentreString("PAUSE",160,185,2);tft.setTextColor(WHITE,RED);tft.drawCentreString("RESET",264,185,2);}
void drawMap(){tft.fillScreen(BG);drawHeader();tft.setTextColor(WHITE,BG);tft.drawString("GPS ROUTE",8,32,2);tft.drawRect(5,55,310,175,GREY);if(gps.valid){tft.setTextColor(GREEN,BG);tft.drawString("LAT "+String(gps.lat,5),12,64,2);tft.drawString("LON "+String(gps.lon,5),12,88,2);tft.drawString("SPD "+String(speedKmh(),1)+" KM/H",12,112,2);tft.drawString("ACC "+String(gps.accuracy,1)+" M",12,136,2);}else{tft.setTextColor(AMBER,BG);tft.drawCentreString("WAITING FOR PHONE GPS",160,120,2);}}
void drawScanner(){tft.fillScreen(BG);drawHeader();tft.setTextColor(WHITE,BG);tft.drawString("PASSIVE RF / BLE",8,32,2);tft.setTextColor(GREY,BG);tft.drawString("Wi-Fi discovery on demand",8,65,2);tft.drawString("BLE advertisements in serial/API",8,90,2);tft.fillRoundRect(8,150,145,48,RED,4);tft.setTextColor(WHITE,RED);tft.drawCentreString("SCAN WIFI",80,167,2);}
void drawAbout(){tft.fillScreen(BG);drawHeader();tft.setTextColor(RED,BG);tft.drawCentreString("SPIDEY OS · VERSION 0.1",160,45,2);tft.setTextColor(WHITE,BG);tft.drawCentreString("DEVELOPED BY Noorzzz",160,82,2);tft.setTextColor(GREY,BG);tft.drawCentreString("ESP32 · TFT · XPT2046 · WiFi + BLE",160,120,2);tft.drawCentreString("© 2026 Noorzzz · SPIDEY PROJECT",160,180,1);}
void render(){switch(screen){case MENU:drawMenu();break;case SPEED:drawSpeed();break;case TIMER:drawTimer();break;case MAP:drawMap();break;case SCANNER:drawScanner();break;case ABOUT:drawAbout();break;}}
void handleGps(){
 if(!http.hasArg("plain")){http.send(400,"text/plain","missing JSON");return;}
 JsonDocument d;auto err=deserializeJson(d,http.arg("plain"));if(err){http.send(400,"text/plain","bad JSON");return;}
 acceptFix(d);http.send(200,"application/json","{\"ok\":true}");
}
void handleStatus(){
 JsonDocument d;d["name"]=APP_NAME;d["gps"]=gps.valid && millis()-gps.received<GPS_STALE_MS;d["speed_kmh"]=speedKmh();d["lat"]=gps.lat;d["lon"]=gps.lon;d["accuracy"]=gps.accuracy;d["trip_km"]=tripKm;d["max_kmh"]=maxKmh;String out;serializeJson(d,out);http.send(200,"application/json",out);
}
void startScanner(){WiFi.scanDelete();WiFi.scanNetworks(true,false);http.send(202,"application/json","{\"scan\":\"started\"}");}
void touchTask(){
 if(!touch.touched())return;TS_Point p=touch.getPoint();int x=map(p.x,TOUCH_X_MIN,TOUCH_X_MAX,0,319);int y=map(p.y,TOUCH_Y_MIN,TOUCH_Y_MAX,0,239);x=constrain(x,0,319);y=constrain(y,0,239);
 if(screen==MENU){if(y>=58&&y<86)screen=SPEED;else if(y<120&&y>=92)screen=TIMER;else if(y<154&&y>=126)screen=MAP;else if(y<188&&y>=160)screen=SCANNER;else if(y>=194)screen=ABOUT;}
 else if(screen==TIMER && y>165){if(x<108){if(!swRunning){swStart=millis();swRunning=true;}}else if(x<212){if(swRunning){swElapsed+=millis()-swStart;swRunning=false;}}else{swElapsed=0;swRunning=false;}}
 else if(screen==SCANNER&&y>145&&x<160)startScanner();
 else screen=MENU;
 render();delay(180);
}
void setup(){
 Serial.begin(115200);pinMode(21,OUTPUT);digitalWrite(21,HIGH);
 tft.init();tft.setRotation(TFT_ROTATION);tft.fillScreen(BG);
 tft.setTextColor(WHITE,BG);tft.drawCentreString("SPIDEY",160,60,4);tft.setTextColor(RED,BG);tft.drawCentreString("V.01  //  SYSTEM BOOT",160,105,2);tft.drawRect(35,160,250,8,GREY);for(int i=0;i<240;i+=8){tft.fillRect(40,162,i,4,RED);delay(12);}
 touch.begin();touch.setRotation(TFT_ROTATION);
 sdReady=SD.begin(SD_CS);
 WiFi.mode(WIFI_AP_STA);WiFi.softAP(AP_SSID,AP_PASSWORD);
 http.on("/",HTTP_GET,[]{http.send(200,"text/html","<h1>SPIDEY OS</h1><p>POST GPS JSON to /api/gps</p>");});
 http.on("/api/gps",HTTP_POST,handleGps);http.on("/api/status",HTTP_GET,handleStatus);http.on("/api/scan",HTTP_POST,startScanner);http.begin();
 NimBLEDevice::init(BLE_NAME);
 render();
}
void loop(){
 http.handleClient();
 if(WiFi.scanComplete()>=0){int n=WiFi.scanComplete();scanRows="";for(int i=0;i<n;i++)scanRows+=WiFi.SSID(i)+" "+WiFi.BSSIDstr(i)+" "+String(WiFi.RSSI(i))+"dBm\n";WiFi.scanDelete();}
 touchTask();
 if(screen==SPEED && millis()%250<20)drawSpeed();
 if(screen==TIMER && millis()%100<15)drawTimer();
 if(gps.valid&&millis()-gps.received>GPS_STALE_MS){gps.speed=0;}
 delay(5);
}
