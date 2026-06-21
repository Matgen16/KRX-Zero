// ============================================================================
// ble_inspector.cpp — Raw BLE packet inspector (all nearby devices)
// ============================================================================
#include "ble_inspector.h"
#include "app.h"
#include "display.h"
#include "sound.h"
#include "ui_design.h"
#include "BLEDevice.h"
#ifdef rand
#undef rand
#endif

#include <algorithm>
using std::min;
using std::max;

#define MAX_DEVS  32
#define ROWS_VIS   5

struct InspectDev {
  char   name[22];
  char   mac[18];
  int8_t rssi;
  int8_t txPower;
  bool   connectable;
  uint8_t  mfrData[31];
  uint8_t  mfrLen;
  char   serviceUUIDs[80];  // comma-separated
  uint16_t appearance;
  bool   hasAppearance;
};

static InspectDev _devs[MAX_DEVS];
static uint8_t    _count=0,_sel=0,_scrollTop=0;
static bool       _scanning=false;
static BLEScan*   _scan=nullptr;

class _ICB : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice& dev) override {
    char mac[18]; strncpy(mac,dev.getAddress().toString().c_str(),17);
    InspectDev* d=nullptr;
    for(uint8_t i=0;i<_count;i++) if(strcmp(_devs[i].mac,mac)==0){d=&_devs[i];break;}
    if(!d){if(_count>=MAX_DEVS)return;d=&_devs[_count++];memset(d,0,sizeof(InspectDev));strncpy(d->mac,mac,17);}
    d->rssi=(int8_t)dev.getRSSI();
    d->connectable=dev.isConnectable();
    if(dev.hasName()) strncpy(d->name,dev.getName(),21);
    else if(!d->name[0]) strncpy(d->name,"[no name]",21);
    d->txPower=dev.hasTXPower()?(int8_t)dev.getTXPower():-127;
    if(dev.hasManufacturerData()){
      std::string md=dev.getManufacturerData();
      d->mfrLen=min((int)md.length(),31);
      memcpy(d->mfrData,md.c_str(),d->mfrLen);
    }
    if(dev.hasServiceUUID()){
      d->serviceUUIDs[0]=0;
      for(int i=0;i<(int)dev.getServiceUUIDCount()&&strlen(d->serviceUUIDs)<74;i++){
        if(i>0) strncat(d->serviceUUIDs,",",79-strlen(d->serviceUUIDs));
        strncat(d->serviceUUIDs,dev.getServiceUUID(i).toString().c_str(),79-strlen(d->serviceUUIDs));
      }
    }
    if(dev.hasAppearance()){d->appearance=dev.getAppearance();d->hasAppearance=true;}
  }
};
static _ICB _cb;

static void _drawRow(uint8_t idx,bool sel){
  uint16_t y=CONTENT_Y+(idx-_scrollTop)*ROW_H;
  drawRowBg(y,sel);
  InspectDev& d=_devs[idx];
  uint8_t bars=d.rssi>=-55?4:d.rssi>=-65?3:d.rssi>=-75?2:d.rssi>=-85?1:0;
  uint16_t col=bars>=3?gHighlightColor:bars==2?COLOR_YELLOW:COLOR_GREY;
  display.fillRoundRect(ICON_PAD,y+(ROW_H-ICON_SIZE)/2,ICON_SIZE,ICON_SIZE,5,RGB565(10,10,30));
  display.setTextSize(2);display.setTextColor(col);
  display.setCursor(ICON_PAD+4,y+(ROW_H-ICON_SIZE)/2+4);display.print("B");
  display.setTextSize(1);
  display.setTextColor(sel?gAccentColor:TEXT_PRIMARY);
  display.setCursor(LABEL_X,y+7);display.print(d.name);
  display.setTextColor(TEXT_MUTED);display.setCursor(LABEL_X,y+19);display.print(d.mac);
  char rb[10];snprintf(rb,sizeof(rb),"%ddBm",d.rssi);
  display.setTextColor(TEXT_SECONDARY);display.setCursor(VALUE_X+20,y+7);display.print(rb);
  display.setTextColor(d.connectable?RGB565(80,220,80):TEXT_MUTED);
  display.setCursor(VALUE_X+20,y+19);display.print(d.connectable?"CONN":"ADVT");
}

static void _drawDetail(){
  if(_count==0)return;
  InspectDev& d=_devs[_sel];
  tftFillRect(0,STATUS_BAR_H,SCREEN_WIDTH,SCREEN_HEIGHT-STATUS_BAR_H,COLOR_BLACK);
  drawAppHeader(d.name[0]?d.name:"BLE Device");
  uint16_t y=CONTENT_Y+2;
  display.setTextSize(1);

  auto row=[&](const char* lbl,const char* val,uint16_t vc=0){
    display.setTextColor(TEXT_MUTED);display.setCursor(4,y);display.print(lbl);
    display.setTextColor(vc?vc:TEXT_PRIMARY);display.setCursor(78,y);
    // Wrap long values
    uint8_t maxW=(SCREEN_WIDTH-82)/6;
    char buf[SCREEN_WIDTH/6+1];strncpy(buf,val,maxW);buf[maxW]=0;
    display.print(buf); y+=12;
  };

  char buf[82];
  row("MAC:",d.mac);
  snprintf(buf,sizeof(buf),"%d dBm",d.rssi); row("RSSI:",buf,d.rssi>=-65?RGB565(80,220,80):d.rssi>=-80?COLOR_YELLOW:COLOR_GREY);
  if(d.txPower!=-127){snprintf(buf,sizeof(buf),"%d dBm",d.txPower);row("TX Power:",buf);}
  row("Mode:",d.connectable?"Connectable":"Non-connectable");
  if(d.hasAppearance){snprintf(buf,sizeof(buf),"0x%04X",d.appearance);row("Appearance:",buf);}

  // Manufacturer data as hex
  if(d.mfrLen>0){
    display.setTextColor(TEXT_MUTED);display.setCursor(4,y);display.print("Mfr Data:");y+=12;
    // Company ID (first 2 bytes, little-endian)
    if(d.mfrLen>=2){
      uint16_t cid=(uint16_t)d.mfrData[0]|((uint16_t)d.mfrData[1]<<8);
      snprintf(buf,sizeof(buf),"CID:0x%04X ",cid);
      for(int i=2;i<d.mfrLen&&strlen(buf)<78;i++){char h[4];snprintf(h,sizeof(h),"%02X ",d.mfrData[i]);strncat(buf,h,81-strlen(buf));}
      display.setTextColor(TEXT_PRIMARY);display.setCursor(4,y);
      // Print up to 2 lines
      char l1[28],l2[28];strncpy(l1,buf,27);l1[27]=0;
      display.print(l1);y+=12;
      if(strlen(buf)>27){strncpy(l2,buf+27,27);l2[27]=0;display.setCursor(4,y);display.print(l2);y+=12;}
    }
  }

  // Service UUIDs
  if(d.serviceUUIDs[0]){
    display.setTextColor(TEXT_MUTED);display.setCursor(4,y);display.print("Services:");y+=12;
    display.setTextColor(TEXT_PRIMARY);display.setCursor(4,y);
    char su[34];strncpy(su,d.serviceUUIDs,33);su[33]=0;
    display.print(su);y+=12;
  }

  display.setTextColor(TEXT_MUTED);display.setCursor(4,SCREEN_HEIGHT-12);display.print("DN=back");
  drawStatusBar();

  while(true){
    buttonsUpdate();BtnEvent e=buttonGetEvent();
    if(e==BTN_DN_TAP||e==BTN_BACK||e==BTN_ENC_CCW){soundBack();return;}
    delay(10);
  }
}

static void _drawAll(){
  tftFillRect(0,STATUS_BAR_H,SCREEN_WIDTH,SCREEN_HEIGHT-STATUS_BAR_H,COLOR_BLACK);
  tftFillRect(0,STATUS_BAR_H,SCREEN_WIDTH,HEADER_H,RGB565(10,10,18));
  display.setTextSize(2);display.setTextColor(COLOR_WHITE);
  display.setCursor(20,STATUS_BAR_H+7);display.print("BLE INSPECT");
  tftFillRect(0,STATUS_BAR_H+HEADER_H-2,SCREEN_WIDTH,2,gAccentColor);
  display.setTextSize(1);
  if(_scanning){display.setTextColor(RGB565(80,220,80));display.setCursor(SCREEN_WIDTH-52,STATUS_BAR_H+10);display.print("SCANNING");}
  else{display.setTextColor(TEXT_MUTED);char b[10];snprintf(b,sizeof(b),"%d devs",_count);display.setCursor(SCREEN_WIDTH-6*(uint8_t)strlen(b)-2,STATUS_BAR_H+10);display.print(b);}

  if(_count==0){
    display.setTextColor(TEXT_SECONDARY);display.setTextSize(1);
    display.setCursor(20,CONTENT_Y+20);display.print(_scanning?"Scanning all BLE...":"No devices found.");
    display.setCursor(20,CONTENT_Y+34);display.print("MID=rescan  DN=back");
  } else {
    uint8_t lim=min((uint8_t)(_scrollTop+ROWS_VIS),_count);
    for(uint8_t i=_scrollTop;i<lim;i++) _drawRow(i,i==_sel);
    if(_count>ROWS_VIS){
      uint16_t th=ROWS_VIS*ROW_H,hh=max(8,(int)(th*ROWS_VIS/_count)),hy=CONTENT_Y+th*_scrollTop/_count;
      tftFillRect(SCREEN_WIDTH-3,CONTENT_Y,3,th,BG_SEPARATOR);
      tftFillRect(SCREEN_WIDTH-3,hy,3,hh,gAccentColor);
    }
    uint16_t hy=CONTENT_Y+ROWS_VIS*ROW_H+4;
    if(hy+8<SCREEN_HEIGHT){display.setTextSize(1);display.setTextColor(TEXT_MUTED);display.setCursor(4,hy);display.print("MID=inspect  MID(rescan)  DN=back");}
  }
  drawStatusBar();
}

static void _enter(){
  _count=0;_sel=0;_scrollTop=0;
  // BLEDevice::init() called once globally in setup() — don't reinit here
  _scan=BLEDevice::getScan();
  _scan->setAdvertisedDeviceCallbacks(&_cb);
  // FIXED: Removed setActiveScan (not in modern API), use setScanInterval/setScanWindow
  _scan->setScanInterval(100);_scan->setScanWindow(99);
  _scanning=true;_scan->startScan(4000);_drawAll();  // FIXED: Duration in ms
}
static void _update(BtnEvent e){
  if(_scanning&&e==BTN_NONE){return;}
  if(e==BTN_NONE)return;
  if(e==BTN_DN_TAP||e==BTN_BACK){if(_scan){_scan->stopScan();}_scanning=false;appExit();return;}  // FIXED: stopScan()
  if(e==BTN_MID_TAP){
    if(_count>0){_scan->stopScan();_scanning=false;_drawDetail();_drawAll();_scanning=true;_scan->startScan(4000);}  // FIXED: API
    else{_scan->stopScan();_count=0;_sel=0;_scrollTop=0;_scanning=true;_scan->startScan(4000);_drawAll();}  // FIXED: API
    return;
  }
  if(e==BTN_ENC_CW&&_sel+1<_count){uint8_t o=_sel++;if(_sel>=_scrollTop+ROWS_VIS)_scrollTop++;_drawRow(o,false);_drawRow(_sel,true);}
  if(e==BTN_ENC_CCW&&_sel>0){uint8_t o=_sel--;if(_sel<_scrollTop)_scrollTop--;_drawRow(o,false);_drawRow(_sel,true);}
}
static void _exit(){if(_scan){_scan->stopScan();_scanning=false;}}  // FIXED: stopScan()
const App appBLEInspector={"BLE Inspector",_enter,_update,_exit};
