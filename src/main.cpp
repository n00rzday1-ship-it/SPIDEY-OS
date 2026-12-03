#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <ArduinoJson.h>
#include <NimBLEDevice.h>
#include "config.h"

TFT_eSPI tft;
SPIClass touchBus(VSPI);
XPT2046_Touchscreen touch(TOUCH_CS, TOUCH_IRQ);
WebServer http(80);
NimBLEScan *bleScanner = nullptr;

static constexpr uint16_t C_BG=0x0861, C_PANEL=0x10A3, C_PANEL2=0x18E6,
  C_CYAN=0x07FF, C_BLUE=0x35BF, C_RED=0xF986, C_PINK=0xF91F,
  C_GREEN=0x07E0, C_AMBER=0xFDE0, C_WHITE=0xFFFF, C_MUTED=0x9CF3,
  C_GRID=0x2128;

struct WifiEntry { String ssid,bssid; int32_t rssi; int channel; bool secure; };
struct BleEntry { String name,address; int rssi; };
WifiEntry wifiList[20]; BleEntry bleList[24];
uint8_t wifiCount=0, bleCount=0, wifiPage=0, blePage=0;
bool wifiScanning=false, bleScanning=false, fsReady=false;
uint32_t wifiScanStarted=0, bleScanStarted=0;
enum Screen : uint8_t { HOME, RADAR, WIFI_LIST, BLE_LIST, SPORTS, ABOUT };
Screen screen=HOME;
uint32_t swStart=0, swElapsed=0, lastUi=0;
bool swRunning=false, intervalMode=false, intervalWork=true;
uint16_t intervalWorkSec=30, intervalRestSec=15;
uint32_t intervalPhaseStart=0, laps=0;
uint32_t lastTouch=0;

String fmtTime(uint32_t ms) {
  uint32_t s=ms/1000; char b[16];
  snprintf(b,sizeof(b),"%02lu:%02lu:%02lu",(unsigned long)(s/3600),(unsigned long)((s/60)%60),(unsigned long)(s%60));
  return String(b);
}
uint16_t signalColor(int rssi) {
  if(rssi>=-55) return C_GREEN;
  if(rssi>=-70) return C_CYAN;
  if(rssi>=-82) return C_AMBER;
  return C_RED;
}
void drawBrandMark(int cx,int cy,int scale) {
  // Original SPIDEY-inspired cyber spider mark: eight legs, central core and RF arcs.
  int r=7*scale;
  tft.drawCircle(cx,cy,r,C_CYAN);
  tft.fillCircle(cx,cy,3*scale,C_RED);
  for(int i=0;i<8;i++){
    float a=(float)i*0.785398f;
    int x1=cx+(int)(r*cosf(a)), y1=cy+(int)(r*sinf(a));
    int x2=cx+(int)(18*scale*cosf(a)), y2=cy+(int)(18*scale*sinf(a));
    int x3=cx+(int)(23*scale*cosf(a+0.12f)), y3=cy+(int)(23*scale*sinf(a+0.12f));
    tft.drawLine(x1,y1,x2,y2,C_BLUE); tft.drawLine(x2,y2,x3,y3,C_PINK);
  }
  tft.drawArc(cx,cy,28*scale,25*scale,210,330,C_RED,C_BG,true);
  tft.drawArc(cx,cy,28*scale,25*scale,30,150,C_CYAN,C_BG,true);
}
void header(const char *title) {
  tft.fillRect(0,0,320,29,C_PANEL);
  tft.drawFastHLine(0,28,320,C_CYAN);
  drawBrandMark(16,14,1);
  tft.setTextColor(C_WHITE,C_PANEL); tft.drawString(title,34,8,2);
  tft.setTextColor(WiFi.softAPgetStationNum()?C_GREEN:C_MUTED,C_PANEL);
  tft.drawRightString("AP",316,3,1);
  tft.setTextColor(bleScanner?C_CYAN:C_MUTED,C_PANEL);
  tft.drawRightString("BLE",316,16,1);
}
void card(int x,int y,int w,int h,uint16_t accent) {
  tft.fillRoundRect(x,y,w,h,C_PANEL,7);
  tft.drawRoundRect(x,y,w,h,6,accent);
  tft.fillRoundRect(x,y,3,h,accent,2);
}
void drawHome() {
  tft.fillScreen(C_BG); header("SPIDEY // RECON");
  drawBrandMark(160,78,2);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_WHITE,C_BG); tft.drawString("SPIDEY-OS",160,116,4);
  tft.setTextColor(C_CYAN,C_BG); tft.drawString("CYBER RECON EDITION",160,139,2);
  card(8,158,148,31,C_BLUE); card(164,158,148,31,C_PINK);
  tft.setTextColor(C_WHITE,C_PANEL); tft.drawCentreString("WIFI SCAN",82,167,2);
  tft.drawCentreString("BLE SCAN",238,167,2);
  card(8,196,96,34,C_CYAN); card(112,196,96,34,C_RED); card(216,196,96,34,C_AMBER);
  tft.setTextColor(C_WHITE,C_PANEL); tft.drawCentreString("RADAR",56,206,2);
  tft.drawCentreString("SPORT",160,206,2); tft.drawCentreString("ABOUT",264,206,2);
  tft.setTextDatum(TL_DATUM);
}
void drawRadar() {
  tft.fillScreen(C_BG); header("SIGNAL RADAR");
  int cx=160,cy=128;
  for(int r=28;r<=92;r+=32)tft.drawCircle(cx,cy,r,C_GRID);
  tft.drawFastHLine(28,cy,264,C_GRID); tft.drawFastVLine(cx,38,178,C_GRID);
  tft.drawCircle(cx,cy,3,C_CYAN);
  // RSSI controls ring distance: this is a signal-strength visualization, not a distance estimate.
  int shown=0;
  for(int i=0;i<wifiCount&&shown<10;i++,shown++){
    int strength=constrain(wifiList[i].rssi,-100,-30);
    int radius=88-(strength+100)*60/70;
    float a=(float)(i*137%360)*0.0174533f;
    int x=cx+(int)(radius*cosf(a)), y=cy+(int)(radius*sinf(a));
    tft.fillCircle(x,y,5,signalColor(wifiList[i].rssi));
    tft.setTextColor(C_WHITE,C_BG); tft.drawCentreString("W",x,y-4,1);
  }
  for(int i=0;i<bleCount&&shown<18;i++,shown++){
    int strength=constrain(bleList[i].rssi,-100,-30);
    int radius=88-(strength+100)*60/70;
    float a=(float)((i+10)*137%360)*0.0174533f;
    int x=cx+(int)(radius*cosf(a)), y=cy+(int)(radius*sinf(a));
    tft.fillCircle(x,y,5,C_PINK); tft.setTextColor(C_WHITE,C_PINK); tft.drawCentreString("B",x,y-4,1);
  }
  tft.setTextColor(C_CYAN,C_BG); tft.drawString("WIFI "+String(wifiCount),8,36,1);
  tft.setTextColor(C_PINK,C_BG); tft.drawRightString("BLE "+String(bleCount),312,36,1);
  tft.setTextColor(C_MUTED,C_BG); tft.drawCentreString("RING = RELATIVE RSSI · NOT RANGE",160,222,1);
}
void drawList(bool isBle) {
  tft.fillScreen(C_BG); header(isBle?"BLE DISCOVERY":"WIFI DISCOVERY");
  tft.setTextColor(C_MUTED,C_BG);
  if(isBle)tft.drawString("NAME / ADDRESS                         RSSI",8,34,1);
  else tft.drawString("SSID / BSSID                  CH  RSSI  SEC",8,34,1);
  int count=isBle?bleCount:wifiCount; int page=isBle?blePage:wifiPage;
  int start=page*6;
  for(int row=0;row<6;row++){
    int i=start+row; if(i>=count)break;
    int y=49+row*29; uint16_t accent=isBle?C_PINK:signalColor(wifiList[i].rssi);
    card(6,y,308,25,accent);
    if(isBle){
      String name=bleList[i].name.length()?bleList[i].name:"Unknown BLE";
      if(name.length()>17)name=name.substring(0,17);
      tft.setTextColor(C_WHITE,C_PANEL); tft.drawString(name,13,y+5,1);
      tft.setTextColor(C_MUTED,C_PANEL); tft.drawString(bleList[i].address,125,y+5,1);
      tft.setTextColor(accent,C_PANEL); tft.drawRightString(String(bleList[i].rssi),307,y+5,1);
    } else {
      String name=wifiList[i].ssid.length()?wifiList[i].ssid:"<hidden>";
      if(name.length()>14)name=name.substring(0,14);
      tft.setTextColor(C_WHITE,C_PANEL); tft.drawString(name,13,y+5,1);
      tft.setTextColor(C_MUTED,C_PANEL); tft.drawString(wifiList[i].bssid,105,y+5,1);
      tft.drawString(String(wifiList[i].channel),231,y+5,1);
      tft.setTextColor(accent,C_PANEL); tft.drawRightString(String(wifiList[i].rssi),279,y+5,1);
      tft.setTextColor(wifiList[i].secure?C_GREEN:C_RED,C_PANEL); tft.drawRightString(wifiList[i].secure?"SEC":"OPEN",309,y+5,1);
    }
  }
  tft.setTextColor(C_CYAN,C_BG); tft.drawString("PREV",10,226,1);
  tft.drawCentreString(String(count)+" DEVICES",160,226,1);
  tft.drawRightString("NEXT",310,226,1);
}
void drawSports() {
  tft.fillScreen(C_BG); header("SPORTS MODE");
  card(8,40,304,86,C_BLUE);
  tft.setTextColor(C_MUTED,C_PANEL); tft.drawCentreString(intervalMode?(intervalWork?"WORK INTERVAL":"REST INTERVAL"):"STOPWATCH",160,52,2);
  uint32_t elapsed=swElapsed+(swRunning?millis()-swStart:0);
  if(intervalMode&&swRunning){uint32_t phase=(millis()-intervalPhaseStart)/1000;uint32_t limit=intervalWork?intervalWorkSec:intervalRestSec;elapsed=(phase>=limit?0:(limit-phase))*1000;}
  tft.setTextColor(C_CYAN,C_PANEL); tft.drawCentreString(fmtTime(elapsed),160,78,4);
  card(8,137,96,42,C_GREEN); card(112,137,96,42,C_AMBER); card(216,137,96,42,C_RED);
  tft.setTextColor(C_BG,C_PANEL); tft.drawCentreString(swRunning?"RUNNING":"START",56,151,2);
  tft.drawCentreString("LAP",160,151,2); tft.drawCentreString("RESET",264,151,2);
  card(8,190,304,37,C_PINK);
  tft.setTextColor(C_WHITE,C_PANEL); tft.drawCentreString("LAPS  "+String(laps)+"     INTERVAL  "+String(intervalWorkSec)+"/"+String(intervalRestSec)+"s",160,201,2);
}
void drawAbout() {
  tft.fillScreen(C_BG); header("SYSTEM STATUS");
  const char *labels[]={"WIFI AP","BLE ENGINE","WIFI FOUND","BLE FOUND","FREE HEAP"};
  String vals[]={WiFi.softAPIP().toString(),bleScanner?"READY":"OFF",String(wifiCount),String(bleCount),String(ESP.getFreeHeap())};
  for(int i=0;i<5;i++){int y=42+i*34;card(8,y,304,28,i%2?C_PINK:C_CYAN);tft.setTextColor(C_MUTED,C_PANEL);tft.drawString(labels[i],16,y+8,1);tft.setTextColor(C_WHITE,C_PANEL);tft.drawRightString(vals[i],304,y+8,1);}
  tft.setTextColor(C_AMBER,C_BG);tft.drawCentreString("PASSIVE DISCOVERY ONLY",160,220,1);
}
void render() {
  switch(screen){case HOME:drawHome();break;case RADAR:drawRadar();break;case WIFI_LIST:drawList(false);break;case BLE_LIST:drawList(true);break;case SPORTS:drawSports();break;case ABOUT:drawAbout();break;}
}
void startWifiScan() {
  if(wifiScanning)return;
  WiFi.scanDelete(); wifiCount=0;
  int result=WiFi.scanNetworks(true,false,false,300);
  wifiScanning=(result==WIFI_SCAN_RUNNING); wifiScanStarted=millis();
}
void collectWifi() {
  if(!wifiScanning)return;
  int n=WiFi.scanComplete();
  if(n==WIFI_SCAN_RUNNING)return;
  wifiScanning=false;
  if(n<0){wifiCount=0;return;}
  wifiCount=(uint8_t)min(n,20);
  for(int i=0;i<wifiCount;i++){
    wifiList[i].ssid=WiFi.SSID(i); wifiList[i].bssid=WiFi.BSSIDstr(i);
    wifiList[i].rssi=WiFi.RSSI(i); wifiList[i].channel=WiFi.channel(i);
    wifiList[i].secure=WiFi.encryptionType(i)!=WIFI_AUTH_OPEN;
  }
  WiFi.scanDelete();
}
void startBleScan() {
  if(!bleScanner||bleScanning)return;
  bleCount=0; bleScanner->setActiveScan(false); bleScanner->setInterval(100); bleScanner->setWindow(80);
  NimBLEScanResults results=bleScanner->getResults(3500,false);
  bleCount=(uint8_t)min(results.getCount(),24);
  for(int i=0;i<bleCount;i++){
    const NimBLEAdvertisedDevice *dev=results.getDevice(i); if(!dev)continue;
    bleList[i].address=String(dev->getAddress().toString().c_str());
    bleList[i].name=dev->haveName()?String(dev->getName().c_str()):String("");
    bleList[i].rssi=dev->getRSSI();
  }
  bleScanner->clearResults(); bleScanning=false;
}
void sendJson(int code,JsonDocument &doc) { String out; serializeJson(doc,out); http.send(code,"application/json",out); }
void statusApi() {
  JsonDocument d; d["device"]="SPIDEY-OS CYBER RECON"; d["wifi_ap"]=WiFi.softAPSSID();
  d["ap_ip"]=WiFi.softAPIP().toString(); d["clients"]=WiFi.softAPgetStationNum();
  d["wifi_count"]=wifiCount; d["ble_count"]=bleCount; d["wifi_scanning"]=wifiScanning;
  d["free_heap"]=ESP.getFreeHeap(); d["uptime_s"]=millis()/1000; d["sports_running"]=swRunning;
  sendJson(200,d);
}
void wifiScanApi() { startWifiScan(); JsonDocument d; d["started"]=wifiScanning; d["state"]=wifiScanning?"scanning":"complete"; sendJson(202,d); }
void wifiApi() {
  collectWifi(); JsonDocument d; d["scanning"]=wifiScanning; JsonArray a=d["networks"].to<JsonArray>();
  for(int i=0;i<wifiCount;i++){JsonObject x=a.add<JsonObject>();x["ssid"]=wifiList[i].ssid;x["bssid"]=wifiList[i].bssid;x["rssi"]=wifiList[i].rssi;x["channel"]=wifiList[i].channel;x["secure"]=wifiList[i].secure;x["band"]="2.4GHz";}
  sendJson(200,d);
}
void bleScanApi() { startBleScan(); JsonDocument d; d["count"]=bleCount; d["state"]="complete"; sendJson(200,d); }
void bleApi() {
  JsonDocument d; d["scanning"]=bleScanning; JsonArray a=d["devices"].to<JsonArray>();
  for(int i=0;i<bleCount;i++){JsonObject x=a.add<JsonObject>();x["name"]=bleList[i].name;x["address"]=bleList[i].address;x["rssi"]=bleList[i].rssi;x["type"]="BLE advertisement";}
  d["count"]=bleCount; sendJson(200,d);
}
void rootApi() { if(fsReady)http.send(200,"text/html",LittleFS.open("/index.html",FILE_READ).readString()); else http.send(503,"text/plain","Companion UI filesystem missing"); }
void touchTask() {
  if(!touch.touched()||millis()-lastTouch<220)return;
  lastTouch=millis(); TS_Point p=touch.getPoint();
  int x=constrain(map(p.x,TOUCH_X_MIN,TOUCH_X_MAX,0,319),0,319);
  int y=constrain(map(p.y,TOUCH_Y_MIN,TOUCH_Y_MAX,0,239),0,239);
  if(screen==HOME){
    if(y>=158&&y<192){screen=x<160?WIFI_LIST:BLE_LIST;if(x<160)startWifiScan();else startBleScan();}
    else if(y>=196){if(x<105)screen=RADAR;else if(x<215)screen=SPORTS;else screen=ABOUT;}
  } else if(screen==WIFI_LIST||screen==BLE_LIST){
    if(y>214){uint8_t &page=(screen==WIFI_LIST)?wifiPage:blePage;int maxPage=((screen==WIFI_LIST?wifiCount:bleCount)+5)/6;if(x<90&&page>0)page--;else if(x>230&&page+1<maxPage)page++;}
    else if(y<29)screen=HOME;
    else if(screen==WIFI_LIST&&y<80)startWifiScan();
    else if(screen==BLE_LIST&&y<80)startBleScan();
  } else if(screen==RADAR){if(y<30)screen=HOME;else {startWifiScan();startBleScan();}}
  else if(screen==SPORTS){
    if(y<29)screen=HOME;
    else if(y>=137&&y<181){
      if(x<106){if(!swRunning){swStart=millis();swRunning=true;intervalPhaseStart=millis();}}
      else if(x<212){laps++;}
      else {swRunning=false;swElapsed=0;laps=0;intervalWork=true;}
    } else if(y>=190){intervalMode=!intervalMode;}
  } else if(screen==ABOUT){screen=HOME;}
  render();
}
void setup() {
  Serial.begin(115200); pinMode(21,OUTPUT); digitalWrite(21,HIGH);
  tft.init(); tft.setRotation(TFT_ROTATION); tft.fillScreen(C_BG);
  touchBus.begin(TOUCH_CLK,TOUCH_MISO,TOUCH_MOSI,TOUCH_CS); touch.begin(touchBus); touch.setRotation(TFT_ROTATION);
  fsReady=LittleFS.begin(false);
  WiFi.mode(WIFI_AP_STA); WiFi.setSleep(false); WiFi.softAP(AP_SSID,AP_PASSWORD);
  http.on("/",HTTP_GET,rootApi); http.serveStatic("/spidey-recon-mark.svg",LittleFS,"/spidey-recon-mark.svg"); http.on("/api/status",HTTP_GET,statusApi);
  http.on("/api/wifi/scan",HTTP_POST,wifiScanApi); http.on("/api/wifi",HTTP_GET,wifiApi);
  http.on("/api/ble/scan",HTTP_POST,bleScanApi); http.on("/api/ble",HTTP_GET,bleApi);
  http.begin();
  NimBLEDevice::init("SPIDEY-OS");
  bleScanner=NimBLEDevice::getScan();
  if(bleScanner){bleScanner->setActiveScan(false);bleScanner->setInterval(100);bleScanner->setWindow(80);}
  render();
}
void loop() {
  http.handleClient(); collectWifi(); touchTask();
  if(screen==SPORTS&&swRunning&&intervalMode){
    uint32_t phase=(millis()-intervalPhaseStart)/1000;
    uint32_t limit=intervalWork?intervalWorkSec:intervalRestSec;
    if(phase>=limit){intervalWork=!intervalWork;intervalPhaseStart=millis();render();}
  }
  if(millis()-lastUi>500){lastUi=millis();if(screen==RADAR)drawRadar();else if(screen==SPORTS)drawSports();}
  delay(4);
}