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
bool timerArmed=false,failWake=false,failStop=false;
int failRtcPin=0;
int slept=0;
constexpr int ESP_OK=0,ESP_ERR_INVALID_ARG=1,ESP_SLEEP_WAKEUP_ALL=99;
constexpr int RTC_GPIO_MODE_OUTPUT_ONLY=1,WIFI_OFF=0,SH110X_DISPLAYOFF=0;
using gpio_num_t=int;
using esp_err_t=int;
int esp_timer_stop(void*){events+="stop;";return failStop?1:0;}
namespace mb6 {
constexpr int TX_PINS[]={25,26};
struct Carrier {static void disconnectLow(){events+="gpio25-low;gpio26-low;";}};
}
int rtc_gpio_init(int pin){return pin==failRtcPin?1:0;}
int rtc_gpio_set_level(int,int v){assert(v==0);return 0;}
int rtc_gpio_set_direction(int,int){return 0;}
int rtc_gpio_hold_en(int pin){events+="hold"+std::to_string(pin)+";";return 0;}
int esp_sleep_disable_wakeup_source(int){events+="clearWake;";timerArmed=false;return 0;}
int esp_sleep_enable_timer_wakeup(uint64_t us){events+="timer;";timerDelay=us;timerArmed=!failWake;return failWake?1:0;}
void esp_deep_sleep_start(){events+="sleep;";++slept;}
struct {template<class T>void println(T){} void flush(){}}Serial;
struct {void clearDisplay(){} void setTextSize(int){} void setCursor(int,int){} template<class T>void println(T){} void display(){} void oled_command(int){}}oled;
uint32_t savedWakeToken=0,sleepTraceKind=0;
int64_t sleepTraceTargetUs=0, clockUs=0;
uint32_t ms=0,ntpSyncSeen=0;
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
struct {int status(){return WL_CONNECTED;} void disconnect(bool){events+="wifiOff;";} void mode(int){}}WiFi;
int mockGettimeofday(timeval *tv,void*){tv->tv_sec=clockUs/1000000;tv->tv_usec=clockUs%1000000;return 0;}
time_t mockTime(time_t*){return clockUs/1000000;}
#define gettimeofday mockGettimeofday
#define time mockTime
void stopNtpClient(){}
void startNtpAttempt(int){}
String myTime(int64_t utc,bool){return utc>0?String("Local time"):String("--");}
'''
cases = r'''
int main(){
 using namespace mb6::power;
 const int64_t day=20776LL*DAY-OFFSET;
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
 assert(events.find("gpio26-low;")<events.find("hold25;") && events.find("hold25;")<events.find("hold26;"));
 assert(events.find("hold26;")<events.find("timer;") && events.find("timer;")<events.find("wifiOff;"));
 assert(logPrefs.writes>0);

 auto prepare=[&](bool wake){
   shared={};shared.wakeEnabled=wake;shared.cfg.wake=692;
   slept=0;shutdownFault=false;hardwareOk=true;timerArmed=true;events.clear();
   failRtcPin=0;failStop=failWake=false;clockUs=(day+250*60)*US;
 };
 prepare(false);enterScheduledSleep();assert(slept==1 && !timerArmed && sleepTraceKind==3 && !savedWakeToken);
 prepare(true);failWake=true;enterScheduledSleep();assert(!slept && shutdownFault && events.find("wifiOff;")==std::string::npos);
 prepare(true);failRtcPin=26;enterScheduledSleep();assert(!slept && shutdownFault && events.find("timer;")==std::string::npos);
 prepare(true);failStop=true;enterScheduledSleep();assert(!slept && shutdownFault && events.find("hold25;")==std::string::npos);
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
        subprocess.run(["g++","-std=c++17","-Wall","-Wextra","-Werror","-I",str(root),"-I",str(root/"tests"/"mocks"),str(input_file),"-o",str(out)],check=True)
        return out
    subprocess.run([build(root/"tests"/"check_logic.cpp","logic")],check=True)
    subprocess.run([build(root/"tests"/"check_carrier.cpp","carrier")],check=True)
    source=Path(tmp)/"integration.cpp"
    source.write_text(shim+logic+hardware+log_io+handlers+json_output+cases)
    result=subprocess.check_output([build(source,"integration")],text=True)
    log=json.loads(result)
    assert log["saved"] and log["entries"][0]["message"]=='quote "test" and slash \\ and newline\n'
    assert any("timer set" in e["message"] for e in log["entries"])
    print("PASS: actual config save/stop handlers, TX-aware shutdown and custom RTC timer, failure paths and restored JSON log.",flush=True)
subprocess.run(["node",str(root/"tests"/"check_web.cjs")],check=True)
