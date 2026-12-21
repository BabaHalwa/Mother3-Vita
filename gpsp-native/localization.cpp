// SPDX-License-Identifier: GPL-2.0-only
#include "localization.h"
#include <algorithm>
#include <iterator>
#include <cstring>
namespace l10n {
namespace {
struct Entry {const char* key;const char* values[8];};
const Entry entries[]{
#include "locales/strings.inc"
};
unsigned language=0;
}
void select(unsigned preference,roms::Language detected){language=preference>=1&&preference<=8?preference-1:unsigned(detected);if(language>=8)language=0;}
unsigned current(){return language;}
const char* tr(const char* key){
 if(!key)return "";
 if(!std::strcmp(key,"@active_variant")){
  static char info[160];
  if(!roms::active)return "";
  const auto& v=*roms::active;
  format(info,sizeof info,"%s v%s / %s",language_names[unsigned(v.language)+1],v.version,v.hq?"@hq_audio":"@standard");return info;
 }
 if(!std::strcmp(key,"@active_profile"))return tr(roms::active&&roms::active->profile?"@enhanced":"@normal_compatibility");
 if(*key!='@')return key;
 const auto* it=std::lower_bound(std::begin(entries),std::end(entries),key,[](const Entry& a,const char* b){return std::strcmp(a.key,b)<0;});
 if(it==std::end(entries)||std::strcmp(it->key,key))return key+1;
 return it->values[language][0]?it->values[language]:it->values[0];
}
std::uint32_t next(const char*& text){
 const auto* p=reinterpret_cast<const unsigned char*>(text);const unsigned first=*p++;
 if(!first)return 0;
 if(first<128){text=reinterpret_cast<const char*>(p);return first;}
 unsigned count=first>=0xc2&&first<=0xdf?1:first>=0xe0&&first<=0xef?2:first>=0xf0&&first<=0xf4?3:0;
 if(!count){++text;return 0xfffd;}
 unsigned value=first&((1u<<(6-count))-1);
 for(unsigned i=0;i<count;++i){if((p[i]&0xc0)!=0x80){++text;return 0xfffd;}value=(value<<6)|(p[i]&63);}
 text=reinterpret_cast<const char*>(p+count);
 if(value<(count==1?0x80:count==2?0x800:0x10000)||value>0x10ffff||(value>=0xd800&&value<=0xdfff))return 0xfffd;
 return value;
}
void trim_utf8(char* buffer,std::size_t capacity){
 if(!capacity)return;
 buffer[capacity-1]=0;
 const char* p=buffer;
 while(*p){const char* start=p;const auto c=next(p);if(c==0xfffd && !(p-start==3 && static_cast<unsigned char>(start[0])==0xef && static_cast<unsigned char>(start[1])==0xbf && static_cast<unsigned char>(start[2])==0xbd)){*const_cast<char*>(start)=0;return;}}
}
}
