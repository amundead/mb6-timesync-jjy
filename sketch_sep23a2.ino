/* MB6 TimeSync v0.4.8 - original ESP32-WROOM, Arduino ESP32 3.x.
 * USB 5V powers ESP32/expansion board and MT3608 input.
 * GPIO25 (3.3V) -> 1k resistor -> TC4420 INPUT; INPUT -> 10k -> GND.
 * Same GPIO25 junction -> 220 ohm resistor -> LED anode; cathode -> GND.
 * TC4420 VDD -> 12V, GND -> common GND, both OUTPUT pins -> IRFZ44N Gate.
 * IRFZ44N Source -> common GND; Drain -> LC node T2.
 * MT3608 VOUT+ (~12V) -> LC node T1. Coil (~0.47mH) and capacitors
 * 153 (15nF), 101 (100pF), 221 (220pF) in parallel between T1 and T2.
 * TC4420 bypass: 333 (33nF) + 105 (1uF), in parallel across VDD/GND.
 * 60 kHz LEDC, 1-bit, duty 1 = 50%, idle 0.
 * Verify pinout, coil current and Drain peak voltage on actual hardware.
 * OLED SH1106 1.3": VCC 3V3, GND, SDA21, SCL22.
 * WiFi stays ON. Auto windows: 8 minutes. Manual: 10 minutes.
 * Configurable daily TX/sleep/wake times in MY 24h format.
 * Auto Deep Sleep defaults OFF. Wake time is saved, wake enable is RTC-only.
 * Status, Konfig and durable rolling Log (30 entries) in the Web UI.
 * Auto wake is RTC-only; power loss / non-timer reset disables it.
 * ESP32 sleep does not cut USB power to MT3608 or the board power LED.
 * Fill WiFi placeholders locally before upload.
 */
#include <Arduino.h>
#include <initializer_list>
#include <cstring>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_system.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>
#include <esp_arduino_version.h>
#include <esp_timer.h>
#include <esp_sntp.h>
#include <sys/time.h>
#include "mb6_config.h"
#include "mb6_log.h"

// Isi maklumat Wi-Fi sendiri sebelum upload.
constexpr char WIFI_SSID[]="NAMA_WIFI_2_4GHZ";
constexpr char WIFI_PASSWORD[]="KATA_LALUAN_WIFI";

constexpr uint8_t TX_PIN=25;
constexpr uint8_t PIN_SDA=21, PIN_SCL=22;
constexpr uint32_t CARRIER_HZ=60000;
constexpr int MANUAL_TX_MINUTES=10;
constexpr int64_t MAX_NTP_AGE_US=2LL*3600*1000000;
constexpr uint32_t NTP_INTERVAL_MS=3600000;
constexpr char NTP_SERVER_1[]="ntp1.sirim.my";
constexpr char NTP_SERVER_2[]="time.cloudflare.com";
constexpr int64_t NTP_ATTEMPT_US=30LL*1000000;
constexpr int64_t NTP_RETRY_US=120LL*1000000;
// Jadual Auto ikut waktu Malaysia UTC+8; kandungan JJY ikut JST UTC+9.

#include <stdint.h>
#include <time.h>

namespace jjy {
constexpr int64_t SECOND = 1000000;
constexpr int64_t MINUTE = 60 * SECOND;
struct Frame { uint8_t bit[60] = {}; };
struct Civil { int year, month, day, hour, minute, second, yday, weekday; };
Civil civil(int64_t utcSeconds, int offsetHours);
Frame encode(const Civil &jst);
int pulseUs(uint8_t symbol);
bool specialMinute(int minute);

struct Input {
  int64_t utcUs, monoUs;
  bool trusted, requested;
  uint32_t syncGeneration;
};
struct Output {
  bool gate = false, active = false;
  int second = 0;
  uint32_t aborted = 0, started = 0;
};
class Engine {
 public:
  Output tick(const Input &in);
 private:
  Frame frame_;
  int64_t frameMinute_ = -1, blockedMinute_ = -1;
  int64_t lastUtc_ = 0, lastMono_ = 0;
  uint32_t generation_ = 0;
  bool seen_ = false, active_ = false;
  Output out_;
};
}

#include <stdlib.h>
#include <initializer_list>
namespace jjy {

Civil civil(int64_t utcSeconds, int offsetHours) {
  time_t shifted = static_cast<time_t>(utcSeconds + offsetHours * 3600LL);
  struct tm t = {};
  gmtime_r(&shifted, &t);
  return {t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour,
          t.tm_min, t.tm_sec, t.tm_yday + 1, t.tm_wday};
}
static void digit(Frame &f, int value, const int *positions, int n) {
  for (int i = 0; i < n; ++i)
    f.bit[positions[i]] = (value >> (n - 1 - i)) & 1;
}
Frame encode(const Civil &t) {
  Frame f;
  const int mt[] = {1,2,3}, mu[] = {5,6,7,8};
  const int ht[] = {12,13}, hu[] = {15,16,17,18};
  const int dh[] = {22,23}, dt[] = {25,26,27,28}, du[] = {30,31,32,33};
  const int yt[] = {41,42,43,44}, yu[] = {45,46,47,48}, wd[] = {50,51,52};
  digit(f,t.minute/10,mt,3);
  digit(f,t.minute%10,mu,4);
  digit(f,t.hour/10,ht,2);
  digit(f,t.hour%10,hu,4);
  digit(f,t.yday/100,dh,2);
  digit(f,(t.yday/10)%10,dt,4);
  digit(f,t.yday%10,du,4);
  digit(f,(t.year%100)/10,yt,4);
  digit(f,t.year%10,yu,4);
  digit(f,t.weekday,wd,3);
  for (int i=12;i<=18;++i) f.bit[36] ^= f.bit[i];
  for (int i=1;i<=8;++i) f.bit[37] ^= f.bit[i];
  for (int p : {0,9,19,29,39,49,59}) f.bit[p]=2;
  return f;
}
int pulseUs(uint8_t symbol) {
  return symbol==2 ? 200000 : symbol==1 ? 500000 : 800000;
}
bool specialMinute(int minute) {
  return minute==15 || minute==45;
}
Output Engine::tick(const Input &in) {
  if(in.utcUs<0) {
    active_=false;
    out_.gate=false;
    out_.active=false;
    return out_;
  }
  const int64_t minute=in.utcUs/MINUTE;
  const int64_t phase=in.utcUs%MINUTE;
  constexpr int64_t FRAME_START_US=20000;
  bool discontinuity=false;
  if(seen_) {
    const int64_t dm=in.monoUs-lastMono_, dw=in.utcUs-lastUtc_;
    // Allow a late callback only across a normal minute boundary. The
    // existing gap and clock-step checks still protect an in-flight frame.
    const bool lateStart=dm<=FRAME_START_US && minute==lastUtc_/MINUTE+1 &&
                         phase<FRAME_START_US;
    discontinuity = dm<0 || (dm>5000 && !lateStart) || llabs(dw-dm)>5000 ||
                    generation_!=in.syncGeneration;
  }
  seen_=true;
  lastMono_=in.monoUs;
  lastUtc_=in.utcUs;
  generation_=in.syncGeneration;
  if(discontinuity) {
    if(active_) ++out_.aborted;
    active_=false;
    blockedMinute_=minute;
  }
  if(!in.trusted || !in.requested) {
    if(active_) blockedMinute_=minute;
    active_=false;
  }
  if(active_ && frameMinute_!=minute) active_=false;
  if(!active_ && in.trusted && in.requested &&
     minute!=blockedMinute_ && phase<FRAME_START_US) {
    const Civil t=civil(in.utcUs/SECOND,9);
    if(!specialMinute(t.minute)) {
      frame_=encode(t);
      frameMinute_=minute;
      active_=true;
      ++out_.started;
    }
  }
  out_.second=static_cast<int>(phase/SECOND);
  out_.active=active_;
  out_.gate=active_ && phase%SECOND<pulseUs(frame_.bit[out_.second]);
  return out_;
}
}

struct SharedState {
  bool synced=false, inhibit=false, outputFault=false, wakeEnabled=false;
  mb6::Config cfg;
  int64_t lastSyncMono=0, lastSyncUtc=0, manualStart=0, manualUntil=0;
  uint32_t generation=0, appliedGeneration=0;
  uint32_t ntpSyncCount=0;
  uint8_t ntpSource=0; // 0=none, 1=SIRIM, 2=Cloudflare; last successful reply.
  jjy::Output tx;
};

inline bool manualActive(const SharedState &s,int64_t mono) {
  return s.manualUntil>mono;
}
inline bool txRequested(const SharedState &s,int64_t mono,int localMinute) {
  if(s.inhibit) return false;
  if(manualActive(s,mono)) return mono>=s.manualStart;
  return (s.cfg.flags&mb6::AUTO) && mb6::scheduled(localMinute,s.cfg);
}
inline const char *modeName(const SharedState &s,int64_t mono) {
  return manualActive(s,mono)?"MANUAL":(s.cfg.flags&mb6::AUTO)?"AUTO":"STOPPED";
}
#if !defined(CONFIG_IDF_TARGET_ESP32)
#error "Select ESP32 Dev Module (original ESP32-WROOM)."
#endif
#if ESP_ARDUINO_VERSION_MAJOR < 3
#error "Install esp32 by Espressif Systems 3.x."
#endif

SharedState shared;
// Retained across timer deep-sleep wake only; never stored in flash/NVS.
RTC_DATA_ATTR uint32_t savedWakeToken=0;
RTC_DATA_ATTR uint32_t sleepTraceKind=0; // 1=daily timer, 3=no timer
RTC_DATA_ATTR int64_t sleepTraceTargetUs=0;
String bootInfo="--",sleepEvidence="No retained sleep record";
portMUX_TYPE stateMux=portMUX_INITIALIZER_UNLOCKED;
jjy::Engine engine;
esp_timer_handle_t envelopeTimer=nullptr;
Adafruit_SH1106G oled(128,64,&Wire,-1);
WebServer server(80);
Preferences prefs,logPrefs;
mb6::Log deviceLog;
bool logOpen=false,logSaveOk=false;
uint32_t nextLogWrite=0;
bool outputFaultLogged=false;
bool oledOk=false, hardwareOk=false, prefsOk=false, saveOk=true;
uint32_t lastScreen=0,lastReconnect=0;
String csrfToken;
uint8_t ntpAttempt=0,lastReportedNtpSource=0;
uint32_t ntpSyncSeen=0,ntpEvent=0;
int64_t ntpAttemptStarted=0,ntpNextAttempt=0;
bool ntpWiFiWasConnected=false,wifiWaitLogged=false;
String ntpMessage="NTP: waiting for WiFi.";
mb6::power::Policy shutdownPolicy;
bool shutdownFault=false;
bool sleepSaveOk=true;

// Only setup()/loop() use the log and its flash, never the TX timer callback.
inline void recordEvent(const char *category,const String &message) {
  Serial.println(message);
  const int64_t utc=time(nullptr);
  deviceLog.add(utc>=mb6::power::MIN_EPOCH?utc:0,category,message.c_str());
}
inline void openLog() {
  logOpen=logSaveOk=logPrefs.begin("mb6log",false);
  if(!logOpen)return;
  for(unsigned i=0;i<mb6::LOG_LIMIT;++i) {
    char key[5];snprintf(key,sizeof(key),"l%02u",i);
    mb6::LogEntry entry={};
    if(logPrefs.isKey(key) && logPrefs.getBytesLength(key)==sizeof(entry) && logPrefs.getBytes(key,&entry,sizeof(entry))==sizeof(entry))
      deviceLog.restore(i,entry);
  }
}
inline bool flushLog() {
  if(!logOpen)return false;
  size_t index=0;
  const mb6::LogEntry *entry=deviceLog.pending(index);
  if(!entry)return false;
  char key[5];snprintf(key,sizeof(key),"l%02u",static_cast<unsigned>(index));
  if(logPrefs.putBytes(key,entry,sizeof(*entry))!=sizeof(*entry)) {
    if(logSaveOk)Serial.println("ERROR: log flash write failed; new events still shown in RAM.");
    logSaveOk=false;return false;
  }
  logSaveOk=true;
  deviceLog.saved(index);
  return true;
}


const char *ntpSourceName(uint8_t source) {
  return source==1?"SIRIM":source==2?"Cloudflare":"--";
}
const char *ntpServerName(uint8_t source) {
  return source==1?NTP_SERVER_1:source==2?NTP_SERVER_2:"--";
}
void setNtpMessage(const String &message,bool persist=false) {
  ntpMessage=message;
  ++ntpEvent;
  if(persist)recordEvent("NTP",message);
  else Serial.println(message);
}
void stopNtpClient() {
  esp_sntp_stop();
  // setservername uses a synchronous tcpip_api_call: wait until the queued
  // stop (and any preceding callback) has finished before another attempt.
  esp_sntp_setservername(0,nullptr);
  ntpAttempt=0;
}
void startNtpAttempt(uint8_t source) {
  stopNtpClient();
  ntpAttempt=source;
  ntpAttemptStarted=esp_timer_get_time();
  setNtpMessage(String(source==2?"SIRIM timeout; NTP connecting: ":
                                "NTP connecting: ")+
                ntpSourceName(source)+" ("+ntpServerName(source)+").",source==2);
  // One configured server per attempt makes the responding source unambiguous.
  // SIRIM is tried first; Cloudflare is the backup after 30 seconds.
  configTime(0,0,ntpServerName(source),nullptr,nullptr);
}

// Ikon kecil pada baris tajuk OLED 128x64.
void drawWiFiIcon(int x,int y) {
  oled.drawLine(x,y+2,x+3,y,SH110X_WHITE);
  oled.drawLine(x+3,y,x+7,y,SH110X_WHITE);
  oled.drawLine(x+7,y,x+10,y+2,SH110X_WHITE);
  oled.drawLine(x+2,y+4,x+5,y+2,SH110X_WHITE);
  oled.drawLine(x+5,y+2,x+8,y+4,SH110X_WHITE);
  oled.drawPixel(x+5,y+6,SH110X_WHITE);
}
void drawClockIcon(int x,int y) {
  oled.drawCircle(x+4,y+4,4,SH110X_WHITE);
  oled.drawLine(x+4,y+4,x+4,y+1,SH110X_WHITE);
  oled.drawLine(x+4,y+4,x+6,y+5,SH110X_WHITE);
}
void drawRadioIcon(int x,int y,bool waves) {
  // Puncak, tiang dan tapak antena
  oled.drawPixel(x+5,y+3,SH110X_WHITE);
  oled.drawLine(x+5,y+4,x+5,y+7,SH110X_WHITE);
  oled.drawLine(x+3,y+7,x+7,y+7,SH110X_WHITE);

  // Gelombang dekat
  oled.drawPixel(x+3,y+2,SH110X_WHITE);
  oled.drawPixel(x+2,y+3,SH110X_WHITE);
  oled.drawPixel(x+7,y+2,SH110X_WHITE);
  oled.drawPixel(x+8,y+3,SH110X_WHITE);

  // Gelombang luar
  oled.drawPixel(x+1,y+1,SH110X_WHITE);
  oled.drawPixel(x+0,y+2,SH110X_WHITE);
  oled.drawPixel(x+0,y+4,SH110X_WHITE);
  oled.drawPixel(x+9,y+1,SH110X_WHITE);
  oled.drawPixel(x+10,y+2,SH110X_WHITE);
  oled.drawPixel(x+10,y+4,SH110X_WHITE);

  // Penanda TX berkelip; bentuk antena tidak berubah
  if(waves)
    oled.drawLine(x+12,y+2,x+13,y+2,SH110X_WHITE);
}

SharedState snapshot();
bool trusted(const SharedState &s,int64_t mono);
String action(const String &name);
String statusJson();
void printStatus();

SharedState snapshot() {
  portENTER_CRITICAL(&stateMux);
  SharedState s=shared;
  portEXIT_CRITICAL(&stateMux);
  return s;
}
bool trusted(const SharedState &s,int64_t mono) {
  return s.synced && mono>=s.lastSyncMono &&
         mono-s.lastSyncMono<MAX_NTP_AGE_US;
}
void onNtp(struct timeval *tv) {
  if(!tv || tv->tv_sec<1704067200LL || tv->tv_sec>=4102444800LL) return;
  // This callback runs on the lwIP thread. Slot 0 is the only configured
  // server; read it here, rather than guessing from the server tried in loop().
  const char *serverName=esp_sntp_getservername(0);
  const uint8_t source=serverName && strcmp(serverName,NTP_SERVER_1)==0?1:
    serverName && strcmp(serverName,NTP_SERVER_2)==0?2:0;
  if(!source)return;
  const int64_t mono=esp_timer_get_time();
  portENTER_CRITICAL(&stateMux);
  shared.synced=true;
  shared.lastSyncMono=mono;
  shared.lastSyncUtc=tv->tv_sec;
  shared.ntpSource=source;
  ++shared.ntpSyncCount;
  ++shared.generation;
  portEXIT_CRITICAL(&stateMux);
}
void serviceNtp() {
  const bool connected=WiFi.status()==WL_CONNECTED;
  const int64_t mono=esp_timer_get_time();
  if(!connected) {
    if(ntpWiFiWasConnected) {
      recordEvent("Wi-Fi","Wi-Fi disconnected");
      stopNtpClient();
      setNtpMessage("NTP: waiting for WiFi.");
    }
    ntpWiFiWasConnected=false;
    if(!wifiWaitLogged && millis()-lastReconnect>=30000) {
      wifiWaitLogged=true;
      recordEvent("Wi-Fi","Wi-Fi still disconnected; reconnecting");
    }
    return;
  }
  if(!ntpWiFiWasConnected) {
    ntpWiFiWasConnected=true;
    wifiWaitLogged=false;
    ntpNextAttempt=0;
    recordEvent("Wi-Fi",String("Wi-Fi connected; IP: ")+WiFi.localIP().toString());
  }
  const SharedState s=snapshot();
  if(s.ntpSyncCount!=ntpSyncSeen) {
    stopNtpClient();
    const SharedState latest=snapshot();
    ntpSyncSeen=latest.ntpSyncCount;
    ntpNextAttempt=mono+static_cast<int64_t>(NTP_INTERVAL_MS)*1000;
    const bool persistSync=latest.ntpSource!=lastReportedNtpSource;
    lastReportedNtpSource=latest.ntpSource;
    setNtpMessage(String("NTP synced: ")+ntpSourceName(latest.ntpSource)+
      " ("+ntpServerName(latest.ntpSource)+").",persistSync);
    return;
  }
  if(ntpAttempt && mono-ntpAttemptStarted>=NTP_ATTEMPT_US) {
    const uint8_t previous=ntpAttempt;
    stopNtpClient();
    // A reply can arrive while stopping. Process it before switching servers.
    if(snapshot().ntpSyncCount!=ntpSyncSeen)return;
    if(previous==1)startNtpAttempt(2);
    else {
      ntpNextAttempt=mono+NTP_RETRY_US;
      // Save the next successful sync as a recovery even on the same server.
      lastReportedNtpSource=0;
      setNtpMessage("NTP: SIRIM + Cloudflare timeout; retry in 120s.",true);
    }
  } else if(!ntpAttempt && mono>=ntpNextAttempt) {
    startNtpAttempt(1);
  }
}
void onEnvelope(void *) {
  static bool gateWasOn=false;
  struct timeval tv;
  gettimeofday(&tv,nullptr);
  const int64_t mono=esp_timer_get_time();
  const int64_t utc=static_cast<int64_t>(tv.tv_sec)*1000000+tv.tv_usec;
  const int m=static_cast<int>((tv.tv_sec/60+480)%1440);
  const SharedState s=snapshot();
  jjy::Output out=engine.tick({utc,mono,trusted(s,mono),
    !s.outputFault && txRequested(s,mono,m),s.generation});
  bool fault=false;
  if(out.gate!=gateWasOn) {
    if(ledcWrite(TX_PIN,out.gate?1:0)) gateWasOn=out.gate;
    else {
      ledcWrite(TX_PIN,0);
      gateWasOn=false;
      fault=true;
      out.gate=false;
      out.active=false;
    }
  }
  portENTER_CRITICAL(&stateMux);
  if(fault) shared.outputFault=true;
  shared.appliedGeneration=s.generation;
  shared.tx=out;
  portEXIT_CRITICAL(&stateMux);
}
String myTime(int64_t utc,bool date) {
  if(utc<=0) return "--";
  auto t=jjy::civil(utc,8);
  char b[48];
  if(date)
    snprintf(b,sizeof(b),"%02d/%02d/%04d %02d:%02d:%02d %s",
      t.day,t.month,t.year,t.hour%12?t.hour%12:12,t.minute,t.second,
      t.hour<12?"AM":"PM");
  else
    snprintf(b,sizeof(b),"%02d:%02d:%02d %s",
      t.hour%12?t.hour%12:12,t.minute,t.second,t.hour<12?"AM":"PM");
  return String(b);
}
String nextSlot(const SharedState &s,int64_t utc) {
  if(!mb6::anyActive(s.cfg)) return "No slots selected";
  if(!(s.cfg.flags&mb6::AUTO)) return "Auto OFF";
  if(!s.synced) return "Waiting NTP";
  const int m=static_cast<int>((utc/60+480)%1440);
  if(mb6::scheduled(m,s.cfg)) return "Window active";
  int d=mb6::untilSlot(m,s.cfg);
  if(d<0)return "No slots selected";
  return myTime((utc/60+d)*60,true);
}
String txState(const SharedState &s,int64_t mono,int64_t utc) {
  if(!hardwareOk || s.outputFault) return "OUTPUT ERROR";
  if(!trusted(s,mono)) return "WAIT NTP / STALE";
  if(s.inhibit) return "UPDATING SETTINGS";
  if(s.tx.active) return "TRANSMITTING";
  if(manualActive(s,mono) && mono<s.manualStart) return "WAIT NEXT MINUTE";
  const int m=static_cast<int>((utc/60+480)%1440);
  if(txRequested(s,mono,m)) {
    if(jjy::specialMinute(static_cast<int>((utc/60)%60)))
      return "SKIP :15 / :45";
    return "WAIT FRAME";
  }
  return (s.cfg.flags&mb6::AUTO)?"WAIT SCHEDULE":"STOPPED";
}
String shutdownStatus() {
  if(shutdownFault)return "ERROR: shutdown failed; TX disabled";
  if(!(snapshot().cfg.flags&mb6::SLEEP))return "Auto Deep Sleep OFF";
  if(!shutdownPolicy.armed())return "Waiting for NTP";
  if(shutdownPolicy.pending())return "Sleep due; waiting for TX to finish";
  return myTime(shutdownPolicy.deadlineUtc(),true);
}
String wakeupStatus() {
  const SharedState s=snapshot();
  if(shutdownFault)return "Sleep fault; no timer armed";
  if(!s.wakeEnabled)return "Auto Wakeup OFF; USB/EN to wake";
  if(!(s.cfg.flags&mb6::SLEEP))return "Auto Deep Sleep is OFF";
  if(!shutdownPolicy.armed())return "Waiting for sleep schedule";
  return myTime(mb6::power::previewWake(
    static_cast<int64_t>(time(nullptr))*mb6::power::US,shutdownPolicy.deadlineUtc(),s.cfg.wake)/mb6::power::US,true);
}
void shutdownFailed(const char *reason) {
  shutdownFault=true;
  hardwareOk=false;
  portENTER_CRITICAL(&stateMux);
  shared.outputFault=true;
  portEXIT_CRITICAL(&stateMux);
  ledcWrite(TX_PIN,0);
  ledcDetach(TX_PIN);
  const gpio_num_t tx=static_cast<gpio_num_t>(TX_PIN);
  // A sleep setup failure may leave the pad routed to RTC. Preload both
  // output latches before releasing the hold, then disconnect PWM at the pad.
  gpio_set_level(tx,0);
  rtc_gpio_set_level(tx,0);
  rtc_gpio_hold_dis(tx);
  rtc_gpio_deinit(tx);
  esp_rom_gpio_connect_out_signal(tx,SIG_GPIO_OUT_IDX,false,false);
  pinMode(TX_PIN,OUTPUT);
  digitalWrite(TX_PIN,LOW);
  recordEvent("Ralat",String("Shutdown error: ")+reason);
}
void enterScheduledSleep() {
  // Freeze NTP generation changes before requesting the timer's mute handshake.
  stopNtpClient();
  // Mute through the same generation handshake used for Preferences writes.
  // Wait for the timer callback to observe inhibit BEFORE touching LEDC/GPIO.
  portENTER_CRITICAL(&stateMux);
  shared.inhibit=true;
  ++shared.generation;
  const uint32_t target=shared.generation;
  portEXIT_CRITICAL(&stateMux);
  bool muted=envelopeTimer==nullptr;
  const uint32_t began=millis();
  while(!muted && millis()-began<200) {
    const SharedState s=snapshot();
    muted=s.appliedGeneration==target && !s.tx.gate;
    if(!muted)delay(1);
  }
  if(!muted) {
    shutdownFailed("TX mute timeout");
    return;
  }
  if(envelopeTimer && esp_timer_stop(envelopeTimer)!=ESP_OK) {
    shutdownFailed("TX timer did not stop");
    return;
  }
  ledcWrite(TX_PIN,0);
  ledcDetach(TX_PIN);
  pinMode(TX_PIN,OUTPUT);
  digitalWrite(TX_PIN,LOW);
  // GPIO25 is RTC-capable on the original ESP32. Latch LOW throughout sleep
  // so TC4420 INPUT stays LOW and the MOSFET stays OFF with 12V still powered.
  const gpio_num_t tx=static_cast<gpio_num_t>(TX_PIN);
  if(rtc_gpio_init(tx)!=ESP_OK || rtc_gpio_set_level(tx,0)!=ESP_OK ||
     rtc_gpio_set_direction(tx,RTC_GPIO_MODE_OUTPUT_ONLY)!=ESP_OK ||
     rtc_gpio_hold_en(tx)!=ESP_OK) {
    shutdownFailed("could not hold GPIO25 LOW");
    return;
  }
  // Clear all old wake sources; only the optional timer may wake this sleep.
  if(esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL)!=ESP_OK) {
    shutdownFailed("could not disable wakeup sources");
    return;
  }
  if(oledOk) {
    oled.clearDisplay();
    oled.setTextSize(1);
    oled.setCursor(0,0);
    oled.println("MB6 TimeSync");
    oled.println("Scheduled shutdown");
    oled.println("TX OFF / Sleeping");
    oled.println(snapshot().wakeEnabled?"RTC wake scheduled":"USB OFF/ON to wake");
    oled.display();
    delay(500);
  }
  const SharedState s=snapshot();
  savedWakeToken=s.wakeEnabled?mb6::power::WAKE_TOKEN:0;
  sleepTraceKind=0;
  sleepTraceTargetUs=0;
  if(s.wakeEnabled) {
    struct timeval now;
    gettimeofday(&now,nullptr);
    const int64_t utcUs=static_cast<int64_t>(now.tv_sec)*mb6::power::US+now.tv_usec;
    const int64_t target=mb6::power::nextUtcUs(utcUs,s.cfg.wake);
    const esp_err_t err=target>utcUs?esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(target-utcUs)):ESP_ERR_INVALID_ARG;
    if(err!=ESP_OK) {
      char error[64];snprintf(error,sizeof(error),"could not arm wake timer (0x%x)",static_cast<unsigned>(err));
      shutdownFailed(error);
      return;
    }
    sleepTraceTargetUs=target;
    recordEvent("Kuasa",String("Deep sleep; timer set for ")+myTime(target/mb6::power::US,true)+" MY");
  } else {
    recordEvent("Kuasa","Deep sleep without wake timer; USB or EN/reset to restart");
  }
  sleepTraceKind=s.wakeEnabled?1:3;
  while(flushLog()) {}
  Serial.flush();
  // Leave the Web UI/OLED available if configuring the wake timer failed.
  if(oledOk)oled.oled_command(SH110X_DISPLAYOFF);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  esp_deep_sleep_start();
}
void serviceScheduledSleep() {
  if(shutdownFault)return;
  const SharedState s=snapshot();
  const int64_t mono=esp_timer_get_time(), utc=time(nullptr);
  const bool fresh=trusted(s,mono);
  const int m=static_cast<int>((utc/60+480)%1440);
  const bool autoWindow=hardwareOk && !s.outputFault && fresh && (s.cfg.flags&mb6::AUTO) && mb6::scheduled(m,s.cfg);
  if(shutdownPolicy.update(utc,mono,fresh,manualActive(s,mono)||autoWindow,
                           (s.cfg.flags&mb6::SLEEP)!=0,s.cfg.sleep))
    enterScheduledSleep();
}
bool persistConfig(const mb6::Config &next) {
  portENTER_CRITICAL(&stateMux);
  shared.inhibit=true;
  ++shared.generation;
  const uint32_t target=shared.generation;
  portEXIT_CRITICAL(&stateMux);
  bool muted=!hardwareOk;
  const uint32_t began=millis();
  while(!muted && millis()-began<100) {
    SharedState s=snapshot();
    muted=s.appliedGeneration==target && !s.tx.gate;
    if(!muted)delay(1);
  }
  const bool saved=muted && prefsOk && prefs.putBytes("config048",&next,sizeof(next))==sizeof(next);
  portENTER_CRITICAL(&stateMux);
  shared.inhibit=false;
  ++shared.generation;
  portEXIT_CRITICAL(&stateMux);
  saveOk=sleepSaveOk=saved;
  if(!saved)recordEvent("Ralat",muted?"Could not save settings to flash":"Could not mute TX to save settings");
  return saved;
}
bool applyConfig(const mb6::Config &next,bool wakeEnabled) {
  const SharedState old=snapshot();
  if((!saveOk || memcmp(&next,&old.cfg,sizeof(next))!=0) && !persistConfig(next))return false;
  portENTER_CRITICAL(&stateMux);
  shared.cfg=next;
  shared.wakeEnabled=wakeEnabled;
  ++shared.generation;
  portEXIT_CRITICAL(&stateMux);
  if((old.cfg.flags&mb6::SLEEP)!=(next.flags&mb6::SLEEP) || old.cfg.sleep!=next.sleep)
    shutdownPolicy=mb6::power::Policy();
  savedWakeToken=wakeEnabled?mb6::power::WAKE_TOKEN:0;
  return true;
}
inline bool readFlag(const String &v) {return v=="1" || v=="0";}
String saveConfigFromWeb() {
  const String automatic=server.arg("auto"),sleepEnabled=server.arg("sleepOn"),wakeEnabled=server.arg("wakeOn");
  const String sleep=server.arg("sleep"),wake=server.arg("wake"),slots=server.arg("slots");
  if(!server.hasArg("slots") || !readFlag(automatic) || !readFlag(sleepEnabled) || !readFlag(wakeEnabled))
    return "ERROR: incomplete configuration.";
  const int sleepMin=mb6::parseTime(sleep.c_str(),sleep.length());
  const int wakeMin=mb6::parseTime(wake.c_str(),wake.length());
  if(sleepMin<0 || wakeMin<0)return "ERROR: enter power times in HH:MM, 24-hour format.";
  mb6::Config next;
  if(!mb6::parseSlots(slots.c_str(),slots.length(),next))
    return "ERROR: use HH:MM, no duplicate times, and a maximum of 12 slots.";
  next.sleep=sleepMin;next.wake=wakeMin;
  next.flags=((automatic=="1" && mb6::anyActive(next))?mb6::AUTO:0)|(sleepEnabled=="1"?mb6::SLEEP:0);
  if(!applyConfig(next,wakeEnabled=="1"))return "ERROR: configuration could not be saved; previous settings kept.";
  return mb6::anyActive(next)?"Konfigurasi disimpan.":"Konfigurasi disimpan. Tiada slot aktif; Auto TX OFF.";
}
String action(const String &name) {
  SharedState s=snapshot();
  const int64_t mono=esp_timer_get_time();
  if(name=="manual") {
    if(!hardwareOk || s.outputFault || !trusted(s,mono))
      return "ERROR: hardware or NTP not ready.";
    if(manualActive(s,mono))
      return "Manual already active; timer unchanged.";
    struct timeval tv;
    gettimeofday(&tv,nullptr);
    const int64_t utc=static_cast<int64_t>(tv.tv_sec)*1000000+tv.tv_usec;
    const int64_t start=mono+jjy::MINUTE-utc%jjy::MINUTE;
    portENTER_CRITICAL(&stateMux);
    shared.manualStart=start;
    shared.manualUntil=start+MANUAL_TX_MINUTES*jjy::MINUTE;
    ++shared.generation;
    portEXIT_CRITICAL(&stateMux);
    return "Manual: next minute, "+String(MANUAL_TX_MINUTES)+
           " minutes, then return to Auto/Stopped.";
  }
  if(name=="auto_on" || name=="auto_off" || name=="stop") {
    const bool enabled=name=="auto_on";
    if(enabled && !mb6::anyActive(s.cfg))return "ERROR: select at least one sync time before enabling Auto.";
    mb6::Config next=s.cfg;
    if(enabled)next.flags|=mb6::AUTO;else next.flags&=~mb6::AUTO;
    if(name=="stop") {
      portENTER_CRITICAL(&stateMux);
      shared.cfg=next;
      shared.manualStart=shared.manualUntil=0;
      ++shared.generation;
      portEXIT_CRITICAL(&stateMux);
      if((next.flags!=s.cfg.flags || !saveOk) && !persistConfig(next))
        return "ERROR: TX stopped, but Auto OFF was not saved to flash.";
      return "TX stopped; Auto OFF saved.";
    }
    if(!applyConfig(next,s.wakeEnabled))return "ERROR: Auto setting could not be saved.";
    return enabled?"Auto ON saved.":"Auto OFF saved.";
  }
  if(name=="ntp") {
    if(WiFi.status()!=WL_CONNECTED)
      return "ERROR: WiFi disconnected.";
    stopNtpClient();
    portENTER_CRITICAL(&stateMux);
    ntpSyncSeen=shared.ntpSyncCount;
    shared.synced=false;
    ++shared.generation;
    portEXIT_CRITICAL(&stateMux);
    startNtpAttempt(1);
    return ntpMessage+" TX waits for fresh time and next minute.";
  }
  return "ERROR: unknown command.";
}
String statusJson() {
  SharedState s=snapshot();
  const int64_t mono=esp_timer_get_time(),utc=time(nullptr);
  const bool manual=manualActive(s,mono);
  const int64_t wait=manual && mono<s.manualStart?
    (s.manualStart-mono+999999)/1000000:0;
  const int64_t remain=manual?
    (s.manualUntil-(mono<s.manualStart?s.manualStart:mono)+999999)/1000000:0;
  String j;
  j.reserve(1200);
  j="{\"time\":\""+(s.synced?myTime(utc,true):String("--"))+"\"";
  j+=",\"wifi\":"+String(WiFi.status()==WL_CONNECTED?"true":"false");
  j+=",\"ntp\":"+String(trusted(s,mono)?"true":"false");
  j+=",\"ntpSource\":\""+String(ntpSourceName(s.ntpSource))+"\"";
  j+=",\"ntpServer\":\""+String(ntpServerName(s.ntpSource))+"\"";
  j+=",\"ntpTarget\":\""+String(ntpSourceName(ntpAttempt))+"\"";
  j+=",\"ntpMsg\":\""+ntpMessage+"\"";
  j+=",\"ntpEvent\":"+String(ntpEvent);
  j+=",\"hardware\":"+String(hardwareOk && !s.outputFault?"true":"false");
  j+=",\"auto\":"+String((s.cfg.flags&mb6::AUTO)?"true":"false");
  j+=",\"slotLimit\":"+String(mb6::MAX_SLOTS);
  j+=",\"slots\":[";
  for(unsigned i=0;i<s.cfg.count;++i) {
    if(i)j+=',';
    j+="{\"minute\":"+String(mb6::minute(s.cfg.slots[i]))+
       ",\"enabled\":"+String(mb6::active(s.cfg.slots[i])?"true":"false")+"}";
  }
  j+="]";
  j+=",\"sleepMinute\":"+String(s.cfg.sleep);
  j+=",\"wakeMinute\":"+String(s.cfg.wake);
  j+=",\"manual\":"+String(manual?"true":"false");
  j+=",\"saved\":"+String(saveOk?"true":"false");
  j+=",\"ip\":\""+WiFi.localIP().toString()+"\"";
  j+=",\"mode\":\""+String(modeName(s,mono))+"\"";
  j+=",\"tx\":\""+txState(s,mono,utc)+"\"";
  j+=",\"next\":\""+nextSlot(s,utc)+"\"";
  j+=",\"shutdown\":\""+shutdownStatus()+"\"";
  j+=",\"sleepEnabled\":"+String((s.cfg.flags&mb6::SLEEP)?"true":"false");
  j+=",\"wakeEnabled\":"+String(s.wakeEnabled?"true":"false");
  j+=",\"sleepSaved\":"+String(sleepSaveOk?"true":"false");
  j+=",\"wakeup\":\""+wakeupStatus()+"\"";
  j+=",\"bootInfo\":\""+bootInfo+"\"";
  j+=",\"sleepEvidence\":\""+sleepEvidence+"\"";
  j+=",\"lastNtp\":\""+myTime(s.lastSyncUtc,true)+"\"";
  j+=",\"age\":"+String(static_cast<long>(s.lastSyncUtc?
      (mono-s.lastSyncMono)/1000000:-1));
  j+=",\"wait\":"+String(static_cast<long>(wait));
  j+=",\"remaining\":"+String(static_cast<long>(remain));
  j+=",\"duration\":"+String(MANUAL_TX_MINUTES*60);
  j+=",\"started\":"+String(s.tx.started);
  j+=",\"aborted\":"+String(s.tx.aborted)+"}";
  return j;
}
void printStatus() {
  Serial.println(statusJson());
}
inline void appendJsonText(String &out,const char *s) {
  out+='"';
  for(const unsigned char *p=reinterpret_cast<const unsigned char *>(s);*p;++p) {
    if(*p=='"' || *p=='\\') {out+='\\';out+=static_cast<char>(*p);}
    else if(*p<32) {char esc[7];snprintf(esc,sizeof(esc),"\\u%04x",static_cast<unsigned>(*p));out+=esc;}
    else out+=static_cast<char>(*p);
  }
  out+='"';
}
String logJson() {
  String out;
  out.reserve(6000);
  out=String("{\"saved\":")+(logSaveOk?"true":"false")+",\"entries\":[";
  bool comma=false;
  for(unsigned i=0;i<mb6::LOG_LIMIT;++i) {
    const mb6::LogEntry *r=deviceLog.atAge(i);
    if(!r)continue;
    if(comma)out+=',';
    comma=true;
    out+="{\"time\":";
    appendJsonText(out,myTime(r->utc,true).c_str());
    out+=",\"type\":";
    appendJsonText(out,r->category);
    out+=",\"message\":";
    appendJsonText(out,r->message);
    out+='}';
  }
  out+="]}";return out;
}

const char WEB_PAGE[] PROGMEM=R"HTML(
<!doctype html>
<html lang="ms"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>MB6 TimeSync</title>
<style>
*{box-sizing:border-box}:root{color-scheme:dark;--page:#101827;--card:#1b2739;--line:#35445b;--text:#edf3ff;--muted:#aebdd1;--accent:#69dfc8}
body{margin:0;background:var(--page);color:var(--text);font:16px/1.45 system-ui,sans-serif}
main{max-width:760px;margin:auto;padding:clamp(16px,4vw,30px)}
h1{font-size:clamp(1.75rem,7vw,2.25rem);margin:0;color:var(--text)}
h2{margin:0 0 12px;font-size:1.12rem}p{margin:8px 0 14px}.sub,.hint,dt{color:var(--muted)}
.sub,.hint{font-size:.9rem}#connection{color:#ffd479;font-size:.9rem;min-height:1.3em}
nav{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;padding:5px;border:1px solid var(--line);border-radius:14px;background:#152033}
button{min-height:42px;padding:8px 13px;border-radius:9px;border:1px solid var(--line);background:#26364b;color:var(--text);font:inherit;font-weight:650;cursor:pointer}
nav button{background:transparent;border-color:transparent;color:var(--muted)}
nav [aria-selected=true],.primary{background:var(--accent);color:#102823;border-color:transparent}
button:disabled{opacity:.45;cursor:default}button:focus-visible,input:focus-visible{outline:2px solid #a8c9ff;outline-offset:3px}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;margin:14px 0;padding:clamp(13px,3vw,20px)}
.clock{font-size:clamp(1.3rem,5vw,1.9rem);font-weight:750;font-variant-numeric:tabular-nums}
dl{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1.5fr);gap:9px 12px;margin:14px 0 0}
dd{margin:0;overflow-wrap:anywhere}label,.row,.actions{display:flex;align-items:center;gap:10px}
.actions{flex-wrap:wrap}label{min-height:36px}.row{margin:7px 0}.row label{flex:1;flex-wrap:wrap}.row input[type=text]{margin-left:auto}
input[type=checkbox]{width:21px;height:21px;margin:0;accent-color:var(--accent);flex:none}
input[type=text]{background:#101827;border:1px solid #546680;color:var(--text);border-radius:7px;width:6.2em;
 padding:8px;text-align:center;font:inherit;font-variant-numeric:tabular-nums}
fieldset{margin:0;padding:0;border:0;min-width:0}legend{padding:0}.savebar{display:flex;gap:10px;flex-wrap:wrap;align-items:center;margin-top:15px}
#message{min-height:1.4em;overflow-wrap:anywhere}.stop{color:#ffb6b0}
#logList{list-style:none;margin:0;padding:0}#logList li{padding:10px 0;border-top:1px solid var(--line);overflow-wrap:anywhere}
.meta{display:block;color:var(--accent);font-size:.84rem;margin-bottom:3px}
[hidden]{display:none!important}
</style></head><body><main>
<header><h1>MB6 TimeSync</h1><p class="sub">JJY 60 kHz · SIRIM / Cloudflare NTP · Malaysia UTC+8 · v0.4.8</p></header>
<p id="connection" role="status">Menyambung…</p>
<nav role="tablist" aria-label="Menu MB6">
<button id="tabStatus" type="button" role="tab" aria-controls="panelStatus" aria-selected="true">Status</button>
<button id="tabConfig" type="button" role="tab" aria-controls="panelConfig" aria-selected="false" tabindex="-1">Konfig</button>
<button id="tabLog" type="button" role="tab" aria-controls="panelLog" aria-selected="false" tabindex="-1">Log</button>
</nav>
<section id="panelStatus" role="tabpanel" aria-labelledby="tabStatus">
<div class="card"><div id="clock" class="clock">--</div><dl>
<dt>Wi-Fi / NTP</dt><dd id="net">--</dd>
<dt>NTP connecting</dt><dd id="ntpTarget">--</dd>
<dt>Last NTP source</dt><dd id="ntpSource">--</dd>
<dt>Mode</dt><dd id="mode">--</dd><dt>TX</dt><dd id="tx">--</dd>
<dt>Next auto slot</dt><dd id="next">--</dd>
<dt>Auto sleep</dt><dd id="shutdown">--</dd><dt>Wakeup after sleep</dt><dd id="wakeup">--</dd>
<dt>Last NTP (MY)</dt><dd id="lastNtp">--</dd><dt>NTP age</dt><dd id="age">--</dd>
<dt>Manual</dt><dd id="manual">--</dd><dt>Frames / aborts</dt><dd id="frames">--</dd>
<dt>Saved setting</dt><dd id="saved">--</dd>
<dt>Boot / wake reason</dt><dd id="bootInfo">--</dd><dt>Previous sleep (RTC)</dt><dd id="sleepEvidence">--</dd>
</dl></div></section>
<section id="panelConfig" role="tabpanel" aria-labelledby="tabConfig" hidden>
<div class="card"><h2>Kawalan</h2><div class="actions">
<button id="start" type="button" disabled>Manual TX · 10 min</button>
<button id="stop" class="stop" type="button" disabled>Stop TX + Auto OFF</button>
<button id="ntp" type="button" disabled>Sync NTP</button>
</div></div>
<form id="settings">
<fieldset id="fields" disabled>
<div class="card"><h2>Jadual TX</h2>
<label><input id="auto" type="checkbox">Auto TX</label>
<p class="hint">Masukkan waktu Malaysia dalam format 24 jam (HH:MM), contoh 23:59. Apabila Auto TX ON, hanya slot bertanda berjalan selama 8 minit.</p>
<div id="slots"></div><button id="addSlot" type="button">+ Tambah waktu</button>
<p id="slotHint" class="hint"></p>
</div>
<div class="card"><h2>Kuasa</h2>
<div class="row"><label><input id="autoSleep" type="checkbox">Auto Deep Sleep</label>
<input id="sleepTime" type="text" maxlength="5" placeholder="04:10" aria-label="Waktu Auto Deep Sleep" required autocomplete="off"></div>
<div class="row"><label><input id="autoWake" type="checkbox">Auto Wakeup</label>
<input id="wakeTime" type="text" maxlength="5" placeholder="23:40" aria-label="Waktu Auto Wakeup" required autocomplete="off"></div>
<p class="hint">Format HH:MM (24 jam, Malaysia). Auto Sleep menunggu TX aktif tamat. Timer guna waktu bangun pertama selepas peranti tidur; jika waktu itu sudah berlalu, ia guna hari berikutnya. Waktu bangun disimpan, tetapi tanda Auto Wakeup kembali OFF selepas USB terputus atau reset biasa. Kekalkan USB ON semasa tidur.</p>
<div class="savebar"><button id="save" class="primary" type="submit">Simpan konfigurasi</button><span id="editState" class="hint"></span></div>
</div></fieldset></form>
<p id="message" role="status"></p></section>
<section id="panelLog" role="tabpanel" aria-labelledby="tabLog" hidden>
<div class="card"><h2>Log peranti</h2>
<p class="hint">30 rekod terkini, paling baharu dahulu. Rekod tertua diganti automatik. Masa “--” bermaksud jam belum diselaraskan. Selepas kuasa kembali, log menunjukkan sebab boot; masa tepat kuasa terputus tidak diketahui.</p>
<p id="logState" class="hint" role="status">Memuatkan log…</p><ul id="logList"></ul>
</div></section>
</main><script>
const token="__TOKEN__",el=id=>document.getElementById(id);
const tabs=["Status","Config","Log"];
let tab="Status",state=null,busy=false,refreshing=false,logging=false,revision=0,dirty=false,online=false;
let rows=[];
const fmt=m=>String(Math.floor(m/60)).padStart(2,"0")+":"+String(m%60).padStart(2,"0");
const validTime=s=>/^(?:[01]\d|2[0-3]):[0-5]\d$/.test(s);
function showTab(name) {
 tab=name;
 for(const t of tabs){
  el("tab"+t).setAttribute("aria-selected",String(t===name));
  el("tab"+t).tabIndex=t===name?0:-1;
  el("panel"+t).hidden=t!==name;
 }
 if(tab==="Log")refreshLog();
}
tabs.forEach((name,i)=>{
 const button=el("tab"+name);
 button.onclick=()=>showTab(name);
 button.onkeydown=e=>{
  let n;
  if(e.key==="ArrowRight")n=(i+1)%tabs.length;
  else if(e.key==="ArrowLeft")n=(i+tabs.length-1)%tabs.length;
  else if(e.key==="Home")n=0;
  else if(e.key==="End")n=tabs.length-1;
  else return;
  e.preventDefault();showTab(tabs[n]);el("tab"+tabs[n]).focus();
 };
});
function create(tag,txt){
 const n=document.createElement(tag);
 if(txt!==undefined)n.textContent=txt;
 return n;
}
function actions() {
 const inactive=!online||busy||!state;
 el("fields").disabled=inactive;
 el("start").disabled=inactive||!state.ntp||!state.hardware||state.manual;
 el("stop").disabled=inactive;
 el("ntp").disabled=inactive||!state.wifi;
}
function updateDraft() {
 const active=rows.some(row=>row.enabled);
 el("auto").disabled=!active;
 if(!active)el("auto").checked=false;
 el("addSlot").disabled=!state||rows.length>=state.slotLimit;
 el("slotHint").textContent=state?rows.length+" / "+state.slotLimit+
   (active?" waktu":" waktu · Tiada slot aktif; Auto TX OFF."):"";
 el("editState").textContent=dirty?"Perubahan belum disimpan.":"";
}
function change(){dirty=true;updateDraft()}
function renderRows(){
 el("slots").replaceChildren();
 rows.forEach((row,i)=>{
  const wrap=create("div");wrap.className="row";
  const label=create("label"), enabled=create("input"), time=create("input");
  enabled.type="checkbox";enabled.checked=row.enabled;
  enabled.onchange=()=>{row.enabled=enabled.checked;change()};
  time.type="text";time.value=row.time;time.placeholder="HH:MM";time.maxLength=5;
  time.required=true;time.autocomplete="off";
  time.setAttribute("aria-label","Waktu slot "+(i+1));
  time.oninput=()=>{row.time=time.value;change()};
  label.append(enabled,create("span","Slot "+(i+1)));
  const remove=create("button","Buang");
  remove.type="button";remove.setAttribute("aria-label","Buang slot "+(i+1));
  remove.onclick=()=>{rows.splice(i,1);renderRows();change()};
  wrap.append(label,time,remove);el("slots").append(wrap);
 });
 updateDraft();
}
let configKey="";
function loadDraft(s){
 const key=JSON.stringify([s.slots,s.auto,s.sleepEnabled,s.wakeEnabled,s.sleepMinute,s.wakeMinute]);
 if(key===configKey)return;
 configKey=key;
 rows=s.slots.map(row=>({time:fmt(row.minute),enabled:row.enabled}));
 el("auto").checked=s.auto;el("autoSleep").checked=s.sleepEnabled;el("autoWake").checked=s.wakeEnabled;
 el("sleepTime").value=fmt(s.sleepMinute);el("wakeTime").value=fmt(s.wakeMinute);
 renderRows();
}
function render(s) {
 state=s;
 el("clock").textContent=s.time;
 el("connection").textContent="Connected · "+s.ip;
 el("net").textContent=(s.wifi?"OK":"OFF")+" / "+(s.ntp?"OK":"WAIT / STALE");
 el("ntpTarget").textContent=s.ntpTarget==="--"?"Idle":s.ntpTarget;
 el("ntpSource").textContent=s.ntpSource==="--"?"--":s.ntpSource+" ("+s.ntpServer+")";
 for(const id of ["mode","tx","next","shutdown","wakeup","lastNtp","bootInfo","sleepEvidence"])el(id).textContent=s[id];
 el("age").textContent=s.age<0?"--":s.age+"s";
 el("manual").textContent=!s.manual?"Inactive":s.wait>0?"Starts in "+s.wait+"s":s.remaining+"s remaining";
 el("frames").textContent=s.started+" / "+s.aborted;el("saved").textContent=s.saved?"OK":"SAVE ERROR";
 if(!dirty)loadDraft(s);
 actions();
}
async function request(path,options={}){
 const controller=new AbortController();
 const timer=setTimeout(()=>controller.abort(),5000);
 try{
  const r=await fetch(path,{...options,cache:"no-store",signal:controller.signal});
  if(!r.ok)throw Error(await r.text());
  return r;
 }finally{clearTimeout(timer)}
}
async function refresh(){
 if(refreshing||busy)return;
 const current=revision;refreshing=true;
 try{
  const s=await (await request("/api/status")).json();
  if(current!==revision||busy)return;
  online=true;render(s);
 }catch(e){
  if(current!==revision||busy)return;
  online=false;el("connection").textContent="Offline · semak Wi-Fi atau alamat IP";
  actions();
 }finally{refreshing=false}
}
async function refreshLog(){
 if(logging||tab!=="Log")return;
 logging=true;
 try{
  const data=await (await request("/api/log")).json();
  const list=el("logList");
  list.replaceChildren(...data.entries.map(entry=>{
   const item=create("li");
   const badge=create("span",entry.time+" · "+entry.type);badge.className="meta";
   item.append(badge,create("span",entry.message));return item;
  }));
  el("logState").textContent=(data.entries.length?data.entries.length+" / 30 rekod":"Tiada rekod")+
    (data.saved?"":" · Simpanan flash tidak tersedia; rekod baharu mungkin hilang selepas reset.");
 }catch(e){el("logState").textContent="Offline · paparan mungkin mengandungi log lama."}
 finally{logging=false}
}
async function control(cmd,extra={}){
 if(busy||!online)return;
 busy=true;++revision;actions();el("message").textContent="Menghantar…";
 try{
  const r=await request("/api/control",{method:"POST",headers:{
    "Content-Type":"application/x-www-form-urlencoded","X-MB6-Token":token
  },body:new URLSearchParams({cmd,...extra}).toString()});
  el("message").textContent=await r.text();
  if(cmd==="config"){dirty=false;configKey="";updateDraft()}
  if(cmd==="stop"&&dirty)el("auto").checked=false;
 }catch(e){el("message").textContent=e.message}
 finally{busy=false;actions();await refresh()}
}
for(const id of ["auto","autoSleep","autoWake"])el(id).onchange=change;
for(const id of ["sleepTime","wakeTime"])el(id).oninput=change;
el("addSlot").onclick=()=>{
 if(!state||rows.length>=state.slotLimit)return;
 rows.push({time:"",enabled:false});renderRows();change();
 const times=el("slots").querySelectorAll('input[type=text]');times[times.length-1].focus();
};
el("settings").onsubmit=e=>{
 e.preventDefault();
 const sleep=el("sleepTime").value.trim(),wake=el("wakeTime").value.trim();
 const times=rows.map(row=>row.time.trim());
 if(!validTime(sleep)||!validTime(wake)||times.some(t=>!validTime(t))){
  el("message").textContent="Masukkan waktu sah dalam format HH:MM (00:00–23:59).";return;
 }
 if(new Set(times).size!==times.length){el("message").textContent="Setiap slot mesti mempunyai waktu berbeza.";return;}
 const flag=id=>el(id).checked?"1":"0";
 return control("config",{auto:flag("auto"),sleepOn:flag("autoSleep"),wakeOn:flag("autoWake"),
   sleep,wake,slots:rows.map((row,i)=>(row.enabled?"1":"0")+times[i]).join(",")});
};
el("start").onclick=()=>control("manual");el("stop").onclick=()=>control("stop");el("ntp").onclick=()=>control("ntp");
refresh();setInterval(()=>{refresh();refreshLog()},3000);
</script></body></html>
)HTML";

bool allowedHost() {
  String host=server.hostHeader();
  return host==WiFi.localIP().toString() ||
         host==WiFi.localIP().toString()+":80";
}
void webHeaders() {
  server.sendHeader("Cache-Control","no-store");
  server.sendHeader("X-Content-Type-Options","nosniff");
  server.sendHeader("X-Frame-Options","DENY");
}
void setupWeb() {
  char token[33];
  snprintf(token,sizeof(token),"%08lx%08lx%08lx%08lx",
    (unsigned long)esp_random(),(unsigned long)esp_random(),
    (unsigned long)esp_random(),(unsigned long)esp_random());
  csrfToken=token;
  const char *headers[]={"X-MB6-Token"};
  server.collectHeaders(headers,1);
  server.on("/",HTTP_GET,[](){
    webHeaders();
    if(!allowedHost()){
      server.send(403,"text/plain","Use the ESP32 IP from Serial command s or the router.");
      return;
    }
    String page=FPSTR(WEB_PAGE);
    page.replace("__TOKEN__",csrfToken);
    server.send(200,"text/html; charset=utf-8",page);
  });
  server.on("/api/status",HTTP_GET,[](){
    webHeaders();
    if(!allowedHost()){
      server.send(403,"text/plain","Invalid host");
      return;
    }
    server.send(200,"application/json",statusJson());
  });
  server.on("/api/log",HTTP_GET,[](){
    webHeaders();
    if(!allowedHost()) {server.send(403,"text/plain","Invalid host");return;}
    server.send(200,"application/json",logJson());
  });
  server.on("/api/control",HTTP_POST,[](){
    webHeaders();
    if(!allowedHost() || server.header("X-MB6-Token")!=csrfToken){
      server.send(403,"text/plain","Reload page; invalid token/host.");
      return;
    }
    const String cmd=server.arg("cmd");
    const String result=cmd=="config"?saveConfigFromWeb():action(cmd);
    server.send(result.startsWith("ERROR")?409:200,"text/plain",result);
  });
  server.onNotFound([](){
    server.send(404,"text/plain","Not found");
  });
  server.begin();
}
void serialCommand(char c) {
  if(c=='t') Serial.println(action("manual"));
  else if(c=='x') Serial.println(action("stop"));
  else if(c=='a') Serial.println(action("auto_on"));
  else if(c=='o') Serial.println(action("auto_off"));
  else if(c=='n') Serial.println(action("ntp"));
  else if(c=='s') printStatus();
  else if(c=='?')
    Serial.println("t=manual x=stop a=auto ON o=auto OFF n=NTP s=status");
}
void drawScreen() {
  if(!oledOk)return;
  const SharedState s=snapshot();
  const int64_t mono=esp_timer_get_time(),utc=time(nullptr);

  oled.clearDisplay();
  oled.setTextColor(SH110X_WHITE);
  oled.setTextSize(1);

  oled.setCursor(0,0);
  oled.print("MB6 TimeSync");
  if(WiFi.status()==WL_CONNECTED)drawWiFiIcon(79,0);
  if(trusted(s,mono))drawClockIcon(96,0);
  const bool txBlink=hardwareOk && !s.outputFault && s.tx.active &&
                     (millis()/1000U)%2U==0;
  drawRadioIcon(114,0,txBlink);

  oled.setCursor(0,8);
  oled.println(s.synced?myTime(utc,false):String("Waiting NTP"));
  oled.printf("WiFi:%s NTP:%s\n",
              WiFi.status()==WL_CONNECTED?"OK":"--",
              trusted(s,mono)?"OK":"--");
  oled.printf("Mode:%s\n",modeName(s,mono));
  oled.printf("TX:%s\n",
              (!hardwareOk || s.outputFault)?"ERROR":
              s.tx.active?"FRAME":"IDLE");
  oled.print("IP:");
  oled.println(WiFi.localIP());

  if(!saveOk) {
    oled.println("WARN: SAVE FAILED");
  } else if(manualActive(s,mono)) {
    if(mono<s.manualStart)
      oled.printf("Start in:%lds\n",
                  (long)((s.manualStart-mono+999999)/1000000));
    else
      oled.printf("Remain:%lds\n",
                  (long)((s.manualUntil-mono+999999)/1000000));
  } else if((s.cfg.flags&mb6::AUTO) && s.synced) {
    int m=(utc/60+480)%1440;
    if(mb6::scheduled(m,s.cfg)) {
      oled.println("Auto window active");
    } else {
      const int next=mb6::untilSlot(m,s.cfg);
      if(next<0)oled.println("Auto: no slots");
      else {
        m=(m+next)%1440;
        oled.printf("Next:%02d:%02d MY\n",m/60,m%60);
      }
    }
  } else {
    oled.println((s.cfg.flags&mb6::AUTO)?"Auto: waiting NTP":"Auto: OFF");
  }
  oled.setCursor(0,56);
  if(ntpAttempt)oled.printf("NTP try:%s",ntpSourceName(ntpAttempt));
  else oled.printf("NTP src:%s",ntpSourceName(s.ntpSource));
  oled.display();
}
void setup() {
  // Release any RTC hold left by a previous scheduled sleep / external reset.
  const gpio_num_t tx=static_cast<gpio_num_t>(TX_PIN);
  gpio_set_level(tx,0);
  rtc_gpio_set_level(tx,0);
  rtc_gpio_hold_dis(tx);
  rtc_gpio_deinit(tx);
  pinMode(TX_PIN,OUTPUT);
  digitalWrite(TX_PIN,LOW);
  pinMode(26,INPUT);
  pinMode(27,INPUT);
  Serial.begin(115200);
  openLog();
  const esp_reset_reason_t reset=esp_reset_reason();
  const esp_sleep_wakeup_cause_t cause=esp_sleep_get_wakeup_cause();
  const char *resetName=reset==ESP_RST_DEEPSLEEP?"DEEP_SLEEP":
    reset==ESP_RST_POWERON?"POWER_ON":reset==ESP_RST_BROWNOUT?"BROWNOUT":
    reset==ESP_RST_EXT?"EXTERNAL_RESET":reset==ESP_RST_SW?"SOFTWARE_RESET":
    reset==ESP_RST_PANIC?"PANIC":reset==ESP_RST_TASK_WDT?"TASK_WATCHDOG":
    reset==ESP_RST_INT_WDT?"INT_WATCHDOG":reset==ESP_RST_WDT?"WATCHDOG":"OTHER_RESET";
  bootInfo=String(resetName)+" ("+String(static_cast<int>(reset))+"); wake="+
    (cause==ESP_SLEEP_WAKEUP_TIMER?String("TIMER"):String(static_cast<int>(cause)));
  if(reset==ESP_RST_DEEPSLEEP && (sleepTraceKind==1 || sleepTraceKind==3)) {
    sleepEvidence=String(sleepTraceKind==1?"DAILY TIMER":"NO TIMER")+
      "; target="+(sleepTraceTargetUs>=1704067200LL*1000000?
      myTime(sleepTraceTargetUs/1000000,true):String("no synced clock"));
    if(cause==ESP_SLEEP_WAKEUP_TIMER)sleepEvidence+="; timer wake observed";
  } else {
    sleepTraceKind=0;sleepTraceTargetUs=0;
  }
  recordEvent("Boot",bootInfo);
  if(reset==ESP_RST_POWERON)recordEvent("Kuasa","Power-on boot; time of any previous power loss is unknown");
  if(reset==ESP_RST_DEEPSLEEP && sleepTraceKind)recordEvent("Kuasa",sleepEvidence);
  shared.wakeEnabled=mb6::power::restoreWake(reset==ESP_RST_DEEPSLEEP,cause==ESP_SLEEP_WAKEUP_TIMER,savedWakeToken);
  savedWakeToken=shared.wakeEnabled?mb6::power::WAKE_TOKEN:0;
  prefsOk=prefs.begin("mb6bypass",false);
  saveOk=sleepSaveOk=prefsOk;
  if(prefsOk) {
    mb6::Config saved;
    const bool hasConfig=prefs.isKey("config048");
    const size_t len=hasConfig?prefs.getBytesLength("config048"):0;
    if(len==sizeof(saved) && prefs.getBytes("config048",&saved,sizeof(saved))==sizeof(saved) && mb6::valid(saved)) {
      shared.cfg=saved;
    } else {
      const uint8_t legacy=prefs.isKey("auto") && prefs.getBool("auto",false)?15:14;
      const uint8_t schedule=prefs.isKey("schedule")?prefs.getUChar("schedule",legacy):legacy;
      shared.cfg=mb6::migrate(schedule,prefs.isKey("deepSleep") && prefs.getUChar("deepSleep",0)==1);
      if(hasConfig) {
        // Invalid new data: retain times where possible but do not TX/sleep automatically.
        shared.cfg.flags=0;saveOk=sleepSaveOk=false;
        recordEvent("Ralat","Invalid saved configuration; Auto TX and Auto Sleep disabled");
      }
    }
  } else {
    shared.cfg=mb6::migrate(14,false);
    recordEvent("Ralat","Settings flash unavailable");
  }
  while(flushLog()) {}
  hardwareOk=ledcSetClockSource(LEDC_USE_APB_CLK)
    && ledcAttachChannel(TX_PIN,CARRIER_HZ,1,0);
  if(hardwareOk) hardwareOk=ledcWrite(TX_PIN,0);
  Wire.begin(PIN_SDA,PIN_SCL);
  Wire.setClock(400000);
  for(uint8_t addr:{0x3C,0x3D}){
    Wire.beginTransmission(addr);
    if(Wire.endTransmission()==0){
      oledOk=oled.begin(addr,true);
      break;
    }
  }
  recordEvent("Wi-Fi","Wi-Fi connecting");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID,WIFI_PASSWORD);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);
  sntp_set_time_sync_notification_cb(onNtp);
  sntp_set_sync_interval(NTP_INTERVAL_MS);
  setupWeb();
  if(hardwareOk){
    esp_timer_create_args_t args={};
    args.callback=onEnvelope;
    args.dispatch_method=ESP_TIMER_TASK;
    args.name="jjy-envelope";
    args.skip_unhandled_events=true;
    hardwareOk=esp_timer_create(&args,&envelopeTimer)==ESP_OK;
    if(hardwareOk)
      hardwareOk=esp_timer_start_periodic(envelopeTimer,1000)==ESP_OK;
  }
  if(!hardwareOk){
    ledcWrite(TX_PIN,0);
    digitalWrite(TX_PIN,LOW);
    recordEvent("Ralat","Could not initialise TX output");
    outputFaultLogged=true;
  }
  Serial.println(
    "MB6 TimeSync v0.4.8: type s for IP/status, or check the router after Wi-Fi connects.");
  serialCommand('?');
}
void loop() {
  serviceNtp();
  while(Serial.available())
    serialCommand(static_cast<char>(Serial.read()));
  server.handleClient();
  serviceScheduledSleep();
  const uint32_t now=millis();
  const SharedState s=snapshot();
  if(s.outputFault && !outputFaultLogged && !shutdownFault) {
    outputFaultLogged=true;
    recordEvent("Ralat","TX output fault; no further frames will be sent");
  }
  // Avoid writing flash in a TX window; serve queued log records from RAM.
  const int64_t mono=esp_timer_get_time(),utc=time(nullptr);
  const int m=static_cast<int>((utc/60+480)%1440);
  const int phase=static_cast<int>((utc%60+60)%60);
  const bool scheduledNow=(s.cfg.flags&mb6::AUTO) &&
    (mb6::scheduled(m,s.cfg) || (phase>=58 && mb6::scheduled((m+1)%1440,s.cfg)));
  if(!s.tx.active && !manualActive(s,mono) && (!trusted(s,mono) || !scheduledNow) &&
      static_cast<int32_t>(now-nextLogWrite)>=0) {
    const bool wrote=flushLog();
    nextLogWrite=now+(wrote?500:10000);
  }
  if(WiFi.status()!=WL_CONNECTED && now-lastReconnect>=30000){
    lastReconnect=now;
    WiFi.reconnect();
  }
  if(now-lastScreen>=1000){
    lastScreen=now;
    drawScreen();
  }
  delay(2);
}

