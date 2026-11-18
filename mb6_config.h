#pragma once
#include <stdint.h>
#include <stddef.h>

namespace mb6 {
constexpr unsigned MAX_SLOTS=12;
constexpr uint16_t ENABLED=0x8000;
constexpr uint16_t AUTO=1, SLEEP=2, FLAGS=AUTO|SLEEP;
constexpr uint16_t DEFAULT_SLEEP=250, DEFAULT_WAKE=1420;
constexpr int AUTO_MINUTES=8;
constexpr uint16_t CONFIG_FORMAT=1;
struct Config {
  uint16_t format=CONFIG_FORMAT, flags=0, count=0, sleep=DEFAULT_SLEEP, wake=DEFAULT_WAKE;
  uint16_t slots[MAX_SLOTS]={};
};
static_assert(sizeof(Config)==(5+MAX_SLOTS)*sizeof(uint16_t),"NVS layout");
inline int minute(uint16_t slot) {return slot&~ENABLED;}
inline bool active(uint16_t slot) {return (slot&ENABLED)!=0;}
inline bool anyActive(const Config &c) {
  for(unsigned i=0;i<c.count;++i) if(active(c.slots[i]))return true;
  return false;
}
inline bool duplicate(const Config &c,int m) {
  for(unsigned i=0;i<c.count;++i)if(minute(c.slots[i])==m)return true;
  return false;
}
inline bool valid(const Config &c) {
  if(c.format!=CONFIG_FORMAT || (c.flags&~FLAGS) || c.count>MAX_SLOTS || c.sleep>=1440 || c.wake>=1440)return false;
  for(unsigned i=0;i<c.count;++i) {
    if(minute(c.slots[i])>=1440)return false;
    for(unsigned k=0;k<i;++k)if(minute(c.slots[i])==minute(c.slots[k]))return false;
  }
  return !(c.flags&AUTO) || anyActive(c);
}
inline Config migrate(uint8_t schedule,bool sleep) {
  Config c;
  const uint16_t defaults[]={1439,119,239};
  c.count=3;
  for(unsigned i=0;i<c.count;++i)c.slots[i]=defaults[i]|((schedule&(2U<<i))?ENABLED:0);
  c.flags=((schedule&1) && anyActive(c)?AUTO:0)|(sleep?SLEEP:0);
  return c;
}
inline bool scheduled(int m,const Config &c) {
  for(unsigned i=0;i<c.count;++i)
    if(active(c.slots[i]) && (m-minute(c.slots[i])+1440)%1440<AUTO_MINUTES)return true;
  return false;
}
inline int untilSlot(int m,const Config &c) {
  int best=-1;
  for(unsigned i=0;i<c.count;++i) {
    if(!active(c.slots[i]))continue;
    const int d=(minute(c.slots[i])-m+1440)%1440;
    if(best<0 || d<best)best=d;
  }
  return best;
}
// Fixed HH:MM in 24-hour Malaysian time.
inline int parseTime(const char *s,size_t n) {
  if(!s || n!=5 || s[2]!=':')return -1;
  const unsigned p[]={0,1,3,4};
  for(unsigned i:p)if(s[i]<'0'||s[i]>'9')return -1;
  const int h=(s[0]-'0')*10+s[1]-'0',m=(s[3]-'0')*10+s[4]-'0';
  return h<24 && m<60?h*60+m:-1;
}
// Each row is "1HH:MM" or "0HH:MM"; comma separates rows.
inline bool parseSlots(const char *s,size_t n,Config &c) {
  Config next=c;
  next.count=0;
  for(auto &slot:next.slots)slot=0;
  if(n && (!s || n>MAX_SLOTS*7-1 || n%7!=6))return false;
  for(size_t i=0;i<n;i+=7) {
    const int m=parseTime(s+i+1,5);
    if((s[i]!='0'&&s[i]!='1') || m<0 || duplicate(next,m) || (i+6<n && s[i+6]!=','))return false;
    next.slots[next.count++]=static_cast<uint16_t>(m)|(s[i]=='1'?ENABLED:0);
  }
  if(!anyActive(next))next.flags&=~AUTO;
  c=next;
  return true;
}

namespace power {
constexpr int64_t US=1000000, DAY=86400, OFFSET=8*3600, MIN_EPOCH=1704067200LL;
constexpr uint32_t WAKE_TOKEN=0x4D423657;
inline bool restoreWake(bool deepSleep,bool timerWake,uint32_t token) {
  return deepSleep && timerWake && token==WAKE_TOKEN;
}
inline int64_t nextUtcUs(int64_t utcUs,uint16_t localMinute) {
  if(utcUs<MIN_EPOCH*US || localMinute>=1440)return 0;
  const int64_t day=(utcUs/US+OFFSET)/DAY;
  int64_t target=(day*DAY+localMinute*60-OFFSET)*US;
  if(target<=utcUs)target+=DAY*US;
  return target;
}
inline int64_t previewWake(int64_t utcUs,int64_t sleepUtc,uint16_t wake) {
  const int64_t sleepUs=sleepUtc*US;
  return nextUtcUs(utcUs>sleepUs?utcUs:sleepUs,wake);
}
class Policy {
 public:
  bool update(int64_t utc,int64_t mono,bool fresh,bool transmitting,bool enabled,uint16_t sleep) {
    if(!enabled) {*this=Policy();return false;}
    if(!deadline_) {
      if(!fresh || utc<MIN_EPOCH)return false;
      deadline_=nextUtcUs(utc*US,sleep)/US;
      dueMono_=mono+(deadline_-utc)*US;
    } else if(!pending_ && fresh) {
      if(utc>=deadline_)pending_=true;
      else dueMono_=mono+(deadline_-utc)*US;
    }
    if(mono>=dueMono_)pending_=true;
    return pending_ && !transmitting;
  }
  bool armed() const {return deadline_!=0;}
  bool pending() const {return pending_;}
  int64_t deadlineUtc() const {return deadline_;}
 private:
  int64_t deadline_=0,dueMono_=0;
  bool pending_=false;
};
}
}
