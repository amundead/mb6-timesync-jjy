#!/usr/bin/env python3
"""Exercise actual firmware handlers, pure scheduling/logging, and browser JS on the host."""
import json
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
fw = (root / "sketch_sep23a2.ino").read_text()
def part(start, end):
    a = fw.index(start)
    return fw[a:fw.index(end, a)]

logic = part("namespace jjy {", "#if !defined(CONFIG_IDF_TARGET_ESP32)")
handlers = part("void shutdownFailed(", "String statusJson() {")
log_io = part("// Only setup()/loop()", "const char *ntpSourceName")
ntp = part("const char *ntpSourceName", "// Ikon kecil") + part("void serviceNtp() {", "void onEnvelope(")
setup_tx = part("void setup() {", "  pinMode(26,INPUT);") + "}\n"
json_output = part("inline void appendJsonText", "const char WEB_PAGE")
shim = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>
#include <cstdlib>
#include <time.h>
#include <sys/time.h>
#include "mb6_config.h"
#include "mb6_log.h"
constexpr int MANUAL_TX_MINUTES=10;
struct String:std::string {
 using std::string::string;
 String(const std::string &s):std::string(s){}
 String(int n):std::string(std::to_string(n)){}
};
'''
hardware = r'''
SharedState shared;
mb6::Log deviceLog;
bool hardwareOk=true,prefsOk=true,saveOk=true,sleepSaveOk=true,ack=true;
bool shutdownFault=false,oledOk=false,logOpen=false,logSaveOk=false;
mb6::power::Policy shutdownPolicy;
void *envelopeTimer=reinterpret_cast<void *>(1);
std::string events;
uint64_t timerDelay=0;
bool timerArmed=false,failWake=false,failRtc=false,failStop=false;
int slept=0;
constexpr int TX_PIN=25,ESP_OK=0,ESP_ERR_INVALID_ARG=1,ESP_SLEEP_WAKEUP_ALL=99;
constexpr int RTC_GPIO_MODE_OUTPUT_ONLY=1,WIFI_OFF=0,SH110X_DISPLAYOFF=0;
using gpio_num_t=int;
using esp_err_t=int;
int esp_timer_stop(void*){events+="stop;";return failStop?1:0;}
void ledcWrite(int,int d){assert(d==0);events+="duty0;";}
void ledcDetach(int){events+="detach;";}
constexpr int OUTPUT=1,LOW=0;
void pinMode(int,int){}
void digitalWrite(int,int v){assert(v==LOW);events+="low;";}
constexpr int SIG_GPIO_OUT_IDX=256;
int gpio_set_level(int pin,int v){assert(pin==TX_PIN && v==0);events+="latchLow;";return 0;}
int rtc_gpio_hold_dis(int){events+="release;";return 0;}
int rtc_gpio_deinit(int){events+="rtcOff;";return 0;}
void esp_rom_gpio_connect_out_signal(int pin,int signal,bool inv,bool enInv){
 assert(pin==TX_PIN && signal==SIG_GPIO_OUT_IDX && !inv && !enInv);events+="gpioRoute;";
}
int rtc_gpio_init(int){return failRtc?1:0;}
int rtc_gpio_set_level(int,int v){assert(v==0);return 0;}
int rtc_gpio_set_direction(int,int){return 0;}
int rtc_gpio_hold_en(int){events+="hold;";return 0;}
int esp_sleep_disable_wakeup_source(int){events+="clearWake;";timerArmed=false;return 0;}
int esp_sleep_enable_timer_wakeup(uint64_t us){events+="timer;";timerDelay=us;timerArmed=!failWake;return failWake?1:0;}
void esp_deep_sleep_start(){events+="sleep;";++slept;}
struct {template<class T>void println(T){} void flush(){}}Serial;
struct {void clearDisplay(){} void setTextSize(int){} void setCursor(int,int){} template<class T>void println(T){} void display(){} void oled_command(int){}}oled;
uint32_t savedWakeToken=0,sleepTraceKind=0;
int64_t sleepTraceTargetUs=0, clockUs=0;
uint32_t ms=0,lastReconnect=0,ntpSyncSeen=0,ntpEvent=0;
uint8_t ntpAttempt=0,lastReportedNtpSource=0;
int64_t ntpAttemptStarted=0,ntpNextAttempt=0;
bool ntpWiFiWasConnected=false,wifiWaitLogged=false;
constexpr int64_t NTP_ATTEMPT_US=30000000,NTP_RETRY_US=120000000;
constexpr int NTP_INTERVAL_MS=3600000;
constexpr char NTP_SERVER_1[]="ntp1.sirim.my",NTP_SERVER_2[]="time.cloudflare.com";
String ntpMessage="NTP test";
#define portENTER_CRITICAL(x) ((void)0)
#define portEXIT_CRITICAL(x) ((void)0)
SharedState snapshot(){return shared;}
bool trusted(const SharedState &s,int64_t){return s.synced;}
int64_t esp_timer_get_time(){return clockUs;}
uint32_t millis(){return ms;}
void delay(int n){ms+=n;if(ack){shared.appliedGeneration=shared.generation;shared.tx.gate=false;}}
struct Preferences {
 bool fail=false;int writes=0;std::map<std::string,std::vector<unsigned char>> blobs;
 bool begin(const char*,bool){return true;}
 bool isKey(const char *key){return blobs.count(key);}
 size_t getBytesLength(const char *key){return blobs.at(key).size();}
 size_t getBytes(const char *key,void *p,size_t n){
   const auto &blob=blobs.at(key);if(n<blob.size())return 0;
   memcpy(p,blob.data(),blob.size());return blob.size();
 }
 size_t putBytes(const char *key,const void *value,size_t n){
   if(std::string(key)=="config048")assert(shared.inhibit && (shared.appliedGeneration==shared.generation || !hardwareOk) && !shared.tx.gate);
   ++writes;
   if(fail)return 0;
   const auto *ptr=static_cast<const unsigned char *>(value);
   blobs[key]=std::vector<unsigned char>(ptr,ptr+n);return n;
 }
}prefs,logPrefs;
struct {
 std::map<std::string,String> args;
 String arg(const char *name){return hasArg(name)?args.at(name):String();}
 bool hasArg(const char *name){return args.count(name);}
}server;
constexpr int WL_CONNECTED=3;
struct {
 int status(){return WL_CONNECTED;}
 void disconnect(bool){events+="wifiOff;";} void mode(int){}
 struct {String toString(){return "192.0.2.1";}} ip;
 auto localIP(){return ip;}
}WiFi;
int mockGettimeofday(timeval *tv,void*){tv->tv_sec=clockUs/1000000;tv->tv_usec=clockUs%1000000;return 0;}
time_t mockTime(time_t*){return clockUs/1000000;}
#define gettimeofday mockGettimeofday
#define time mockTime
void esp_sntp_stop(){}
void esp_sntp_setservername(int,const char*){}
void configTime(int,int,const char*,const char*,const char*){}
String myTime(int64_t utc,bool){return utc>0?String("Local time"):String("--");}
'''
cases = r'''
int main(){
 using namespace mb6::power;
 const int64_t day=20776LL*DAY-OFFSET;
 const int64_t frame=(day+120)*US;
 auto startFrame=[&](int64_t late,int64_t elapsed,uint32_t generation){
   jjy::Engine e;
   e.tick({frame-1,10000,true,false,0});
   return e.tick({frame+late,10000+elapsed,true,true,generation}).active;
 };
 assert(startFrame(12000,12001,0));
 assert(startFrame(19999,20000,0));
 assert(!startFrame(20000,20001,0));
 assert(!startFrame(12000,1000,0)); // wall clock jumped
 assert(!startFrame(12000,12001,1)); // NTP generation changed
 jjy::Engine active;
 assert(active.tick({frame,0,true,true,0}).active);
 assert(active.tick({frame+6000,6000,true,true,0}).aborted==1);

 setup();
 assert(events=="latchLow;release;rtcOff;low;");
 events.clear();
 clockUs=(day+250*60)*US;
 shared={};shared.synced=true;shared.cfg=mb6::migrate(14,false);
 openLog();assert(logSaveOk);
 server.args={{"auto","1"},{"sleepOn","1"},{"wakeOn","1"},{"sleep","04:10"},{"wake","11:32"},{"slots","104:08,004:12"}};
 assert(saveConfigFromWeb()=="Konfigurasi disimpan.");
 assert(shared.cfg.count==2 && shared.cfg.sleep==250 && shared.cfg.wake==692);
 assert((shared.cfg.flags&mb6::FLAGS)==mb6::FLAGS && shared.wakeEnabled);
 assert(prefs.getBytesLength("config048")==sizeof(mb6::Config));
 assert(txRequested(shared,clockUs,248) && !txRequested(shared,clockUs,256));
 assert(savedWakeToken==WAKE_TOKEN);
 const int writes=prefs.writes;
 assert(saveConfigFromWeb()=="Konfigurasi disimpan." && prefs.writes==writes);
 server.args["sleep"]="99:00";
 assert(saveConfigFromWeb().find("ERROR")==0 && shared.cfg.sleep==250);
 server.args["sleep"]="04:11";prefs.fail=true;
 assert(saveConfigFromWeb().find("ERROR")==0 && shared.cfg.sleep==250);
 prefs.fail=false;
 server.args["slots"]="104:08,004:08";
 assert(saveConfigFromWeb().find("ERROR")==0 && shared.cfg.count==2);
 server.args["slots"]="";
 assert(saveConfigFromWeb().find("Konfigurasi disimpan")==0 && !shared.cfg.count && !(shared.cfg.flags&mb6::AUTO));
 assert(action("auto_on").find("ERROR")==0);
 server.args["slots"]="104:08";server.args["sleep"]="04:10";
 assert(saveConfigFromWeb()=="Konfigurasi disimpan.");
 prefs.fail=true;assert(action("stop").find("ERROR")==0 && !(shared.cfg.flags&mb6::AUTO));
 assert(action("sleep_test").find("ERROR")==0);
 prefs.fail=false;assert(saveConfigFromWeb()=="Konfigurasi disimpan.");

 // At 04:10 an enabled 04:08 window defers sleep until 04:16, then arms custom time.
 clockUs=(day+249*60)*US;serviceScheduledSleep();assert(!slept);
 clockUs=(day+250*60)*US;serviceScheduledSleep();assert(!slept && shutdownPolicy.pending());
 clockUs=(day+256*60)*US;serviceScheduledSleep();
 assert(slept==1 && timerArmed && timerDelay==uint64_t((692-256)*60)*US && sleepTraceKind==1);
 assert(events.find("hold;")<events.find("timer;") && events.find("timer;")<events.find("wifiOff;"));
 assert(logPrefs.writes>0);

 auto prepare=[&](bool wake){
   shared={};shared.wakeEnabled=wake;shared.cfg.wake=692;
   slept=0;shutdownFault=false;hardwareOk=true;timerArmed=true;events.clear();
   failRtc=failStop=failWake=false;clockUs=(day+250*60)*US;
 };
 prepare(false);enterScheduledSleep();assert(slept==1 && !timerArmed && sleepTraceKind==3 && !savedWakeToken);
 prepare(true);failWake=true;enterScheduledSleep();assert(!slept && shutdownFault && events.find("wifiOff;")==std::string::npos);
 prepare(true);failRtc=true;enterScheduledSleep();assert(!slept && shutdownFault && events.find("timer;")==std::string::npos);
 prepare(true);failStop=true;enterScheduledSleep();assert(!slept && shutdownFault && events.find("hold;")==std::string::npos);
 const std::string forcedLow="duty0;detach;latchLow;release;rtcOff;gpioRoute;low;";
 assert(events=="stop;"+forcedLow && shared.outputFault);
 prepare(true);ack=false;enterScheduledSleep();ack=true;
 assert(!slept && shutdownFault && shared.outputFault && events==forcedLow);

 // Exercise the actual NTP service and count writes, not just visible messages.
 while(flushLog()){}
 const int beforeNtp=logPrefs.writes;
 ntpWiFiWasConnected=true;
 auto drain=[&](){while(flushLog()){} return logPrefs.writes-beforeNtp;};
 auto reply=[&](uint8_t source){shared.ntpSource=source;++shared.ntpSyncCount;serviceNtp();};
 serviceNtp();assert(ntpAttempt==1 && drain()==0);
 reply(1);assert(drain()==1 && ntpMessage.find("NTP synced: SIRIM")==0);
 for(int hour=0;hour<24;++hour){
   clockUs=ntpNextAttempt;const auto event=ntpEvent;
   serviceNtp();assert(ntpAttempt==1);
   reply(1);assert(ntpEvent==event+2 && drain()==1);
 }
 clockUs=ntpNextAttempt;serviceNtp();clockUs+=NTP_ATTEMPT_US;serviceNtp();
 assert(ntpAttempt==2 && drain()==2);
 reply(2);assert(drain()==3);
 clockUs=ntpNextAttempt;serviceNtp();reply(1);assert(drain()==4);
 clockUs=ntpNextAttempt;serviceNtp();clockUs+=NTP_ATTEMPT_US;serviceNtp();
 clockUs+=NTP_ATTEMPT_US;serviceNtp();assert(drain()==6 && ntpAttempt==0);
 // A full outage makes the next success significant, even on the same server.
 clockUs=ntpNextAttempt;serviceNtp();assert(ntpAttempt==1);
 reply(1);assert(drain()==7 && ntpMessage.find("NTP synced: SIRIM")==0);
 clockUs=ntpNextAttempt;serviceNtp();reply(1);assert(drain()==7);
 recordEvent("Ralat","quote \"test\" and slash \\ and newline\n");
 while(flushLog()){}
 deviceLog=mb6::Log();openLog();
 const auto *last=deviceLog.atAge(0);assert(last && std::string(last->category)=="Ralat");
 puts(logJson().c_str());
}
'''
with tempfile.TemporaryDirectory(prefix="mb6-048-") as tmp:
    def build(input_file,name):
        out=Path(tmp)/name
        subprocess.run(["g++","-std=c++17","-Wall","-Wextra","-Werror","-I",str(root),str(input_file),"-o",str(out)],check=True)
        return out
    subprocess.run([build(root/"tests"/"check_logic.cpp","logic")],check=True)
    source=Path(tmp)/"integration.cpp"
    source.write_text(shim+logic+hardware+log_io+ntp+handlers+json_output+setup_tx+cases)
    result=subprocess.check_output([build(source,"integration")],text=True)
    log=json.loads(result)
    assert log["saved"] and log["entries"][0]["message"]=='quote "test" and slash \\ and newline\n'
    assert any("timer set" in e["message"] for e in log["entries"])
    print("PASS: late TX start, fail-safe GPIO, RTC wake, NTP log filtering, config handlers and restored JSON log.",flush=True)
subprocess.run(["node",str(root/"tests"/"check_web.cjs")],check=True)
