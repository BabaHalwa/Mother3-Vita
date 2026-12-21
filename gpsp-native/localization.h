// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "rom_variants.h"
#include <cstdint>
#include <cstdio>
namespace l10n {
inline constexpr const char* language_names[]{"@automatic_rom","English","Español","Français","Deutsch","Português (Brasil)","Italiano","Polski","Русский"};
void select(unsigned preference,roms::Language detected);
unsigned current();
const char* tr(const char* key);
std::uint32_t next(const char*& text);
void trim_utf8(char* buffer,std::size_t capacity);
inline const char* argument(const char* s){return tr(s);}
inline const char* argument(char* s){return tr(s);}
template<class T> T argument(T value){return value;}
template<class... Args> int format(char* out,std::size_t size,const char* key,Args... args){
    int result;
    if constexpr(sizeof...(Args)==0) result=std::snprintf(out,size,"%s",tr(key));
    else result=std::snprintf(out,size,tr(key),argument(args)...);
    trim_utf8(out,size);return result;
}
}
