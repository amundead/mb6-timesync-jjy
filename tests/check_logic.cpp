#include "../mb6_config.h"
#include "../mb6_log.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

int main() {
  const char *input="123:58,001:15,102:20";
  for(unsigned flags=0;flags<16;++flags)for(bool sleep:{false,true}){
    const auto c=mb6::migrate(flags,sleep);
    assert(mb6::valid(c) && c.count==3 && c.sleep==250 && c.wake==1420);
    assert(bool(c.flags&mb6::SLEEP)==sleep);
    assert(bool(c.flags&mb6::AUTO)==bool((flags&1) && (flags>>1)));
    for(unsigned i=0;i<3;++i)assert(mb6::active(c.slots[i])==bool(flags&(2<<i)));
  }
  mb6::Config config;
  assert(mb6::parseSlots(input,strlen(input),config));
  for(int m=0;m<1440;++m) {
    const bool expected=m>=1438||m<6||(m>=140&&m<148);
    assert(mb6::scheduled(m,config)==expected);
  }
  assert(mb6::untilSlot(70,config)==70);
  assert(mb6::untilSlot(1439,config)==141);
  for(const char *bad:{"24:00","23:60","2:00","12:5 ","-1:02","06 30","00:00\n","99:99"})assert(mb6::parseTime(bad,strlen(bad))==-1);
  assert(mb6::parseTime("00:00",5)==0 && mb6::parseTime("23:59",5)==1439);
  for(const char *bad:{"107:00,007:00","107:00,","207:00","007:00;106:00","103:60"," 103:50"}){
    assert(!mb6::parseSlots(bad,strlen(bad),config));
    assert(config.count==3 && mb6::minute(config.slots[0])==1438);
  }
  const char *many="100:00,101:00,102:00,103:00,104:00,105:00,106:00,107:00,108:00,109:00,110:00,111:00";
  assert(mb6::parseSlots(many,strlen(many),config) && config.count==12 && mb6::valid(config));
  const char *over="100:00,101:00,102:00,103:00,104:00,105:00,106:00,107:00,108:00,109:00,110:00,111:00,112:00";
  assert(!mb6::parseSlots(over,strlen(over),config) && config.count==12);
  config.flags=mb6::AUTO;
  assert(mb6::parseSlots("",0,config) && !config.count && !(config.flags&mb6::AUTO));
  config=mb6::Config();config.flags=mb6::AUTO;
  assert(mb6::parseSlots("008:00",6,config)&&!mb6::anyActive(config)&&!(config.flags&mb6::AUTO));

  using namespace mb6::power;
  const int64_t day=20776LL*DAY-OFFSET; // local midnight (Unix day boundary minus MY offset)
  assert(day%DAY==DAY-OFFSET);
  const int64_t sleep=day+256*60,wake=day+1411*60;
  for(int m=0;m<1440;++m) {
    const int64_t now=day+60*m;
    const auto nap=nextUtcUs(now*US,256)/US;
    assert(nap==sleep+(m>=256?DAY:0));
    assert(previewWake(now*US,nap,1411)==(wake+(m>=256?DAY:0))*US);
  }
  assert(nextUtcUs(wake*US-1,1411)==wake*US);
  assert(nextUtcUs(wake*US,1411)==(wake+DAY)*US);
  assert(previewWake((wake+1)*US,sleep,1411)==(wake+DAY)*US);
  assert(previewWake((day+1430*60)*US,day+1435*60,5)==(day+DAY+300)*US);
  assert(restoreWake(true,true,WAKE_TOKEN));
  assert(!restoreWake(false,true,WAKE_TOKEN) && !restoreWake(true,false,WAKE_TOKEN));
  Policy policy;
  assert(!policy.update(sleep-5,0,false,false,true,256));
  assert(!policy.update(sleep-5,0,true,false,true,256));
  assert(!policy.update(sleep,5*US,false,true,true,256) && policy.pending());
  assert(policy.update(sleep+120,125*US,false,false,true,256));
  assert(!policy.update(sleep+120,125*US,true,false,false,256) && !policy.armed());
  assert(!policy.update(sleep+120,125*US,true,false,true,256) && policy.deadlineUtc()==sleep+DAY);

  mb6::Log log;
  mb6::LogEntry flash[mb6::LOG_LIMIT]={};
  for(unsigned i=1;i<=83;++i) {
    char msg[16];snprintf(msg,sizeof(msg),"record %u",i);
    log.add(1800000000+i,"NTP",msg);
    size_t index;
    if(i==1) {
      assert(log.pending(index) && index==0);
      assert(log.pending(index) && index==0); // Failed writes do not discard pending data.
    }
    while(const auto *e=log.pending(index)){flash[index]=*e;log.saved(index);}
  }
  mb6::Log reboot;
  for(unsigned i=0;i<mb6::LOG_LIMIT;++i)reboot.restore(i,flash[i]);
  for(unsigned i=0;i<mb6::LOG_LIMIT;++i) {
    const auto *got=reboot.atAge(i);
    assert(got && got->seq==83-i && got->utc==1800000083-i);
  }
  assert(!reboot.atAge(30));
  reboot.add(0,"Boot","Power-on boot");
  assert(reboot.atAge(0)->seq==84 && reboot.atAge(0)->utc==0 && reboot.atAge(29)->seq==55);
  mb6::Log rapid;
  for(int i=0;i<42;++i)rapid.add(0,"Ralat","queued, not yet written");
  size_t index;
  assert(rapid.pending(index)->seq==13);
  puts("PASS: migration, custom/disabled slots and midnight TX, timers/RTC restore, durable rolling 30-event log.");
}
