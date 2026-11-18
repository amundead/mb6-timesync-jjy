#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace mb6 {
constexpr size_t LOG_LIMIT=30;
struct LogEntry {
  int64_t utc;
  uint32_t seq;
  uint32_t reserved;
  char category[12];
  char message[116];
};
static_assert(sizeof(LogEntry)==144,"Stored log layout");
class Log {
 public:
  void restore(size_t index,const LogEntry &entry) {
    if(index>=LOG_LIMIT || !entry.seq || (entry.seq-1)%LOG_LIMIT!=index ||
       !memchr(entry.category,0,sizeof(entry.category)) ||
       !memchr(entry.message,0,sizeof(entry.message)))return;
    records_[index]=entry;
    if(entry.seq>latest_)latest_=entry.seq;
  }
  void add(int64_t utc,const char *category,const char *message) {
    const uint32_t seq=++latest_;
    const size_t i=(seq-1)%LOG_LIMIT;
    LogEntry &r=records_[i];
    r={};r.utc=utc;r.seq=seq;
    strncpy(r.category,category,sizeof(r.category)-1);
    strncpy(r.message,message,sizeof(r.message)-1);
    dirty_[i]=true;
  }
  const LogEntry *atAge(size_t age) const {
    if(age>=LOG_LIMIT || age>=latest_)return nullptr;
    const uint32_t seq=latest_-age;
    const LogEntry &r=records_[(seq-1)%LOG_LIMIT];
    return r.seq==seq?&r:nullptr;
  }
  const LogEntry *pending(size_t &index) const {
    for(size_t age=LOG_LIMIT;age>0;--age) {
      const LogEntry *r=atAge(age-1);
      if(!r)continue;
      const size_t i=(r->seq-1)%LOG_LIMIT;
      if(dirty_[i]) {index=i;return r;}
    }
    return nullptr;
  }
  void saved(size_t index) {if(index<LOG_LIMIT)dirty_[index]=false;}
 private:
  LogEntry records_[LOG_LIMIT]={};
  bool dirty_[LOG_LIMIT]={};
  uint32_t latest_=0;
};
}
