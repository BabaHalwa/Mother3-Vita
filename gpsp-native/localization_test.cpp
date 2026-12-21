// SPDX-License-Identifier: GPL-2.0-only
#include "localization.h"
#include "quick_menu.h"
#include <cassert>
#include <cstring>
#include <cstdio>
namespace {struct Entry{const char* key;const char* values[8];};const Entry table[]{
#include "locales/strings.inc"
};}
int main(){
 unsigned checked=0;
 for(unsigned lang=0;lang<8;++lang){
  l10n::select(0,roms::Language(lang));assert(l10n::current()==lang);
  for(const auto& row:table){assert(!std::strcmp(l10n::tr(row.key),row.values[lang]));const char* p=l10n::tr(row.key);while(*p){auto cp=l10n::next(p);assert(cp!=0xfffd);}++checked;}
  l10n::select(lang+1,roms::Language((lang+1)%8));assert(l10n::current()==lang);
 }
 char buffer[5];l10n::format(buffer,sizeof buffer,"%s","\xd0\x90\xd0\x91\xd0\x92");assert(!std::strcmp(buffer,"\xd0\x90\xd0\x91"));
 char truncated[]{char(0xef),0};l10n::trim_utf8(truncated,sizeof truncated);assert(!truncated[0]);
 const char* bad="\xc0\xaf";assert(l10n::next(bad)==0xfffd);
 for(const auto& v:roms::variants){assert(roms::lookup(v.crc,v.size,v.sha256)==&v);assert(!roms::lookup(v.crc^1,v.size,v.sha256));assert(!roms::lookup(v.crc,v.size-1,v.sha256));assert(!roms::lookup(v.crc,v.size,"wrong"));}
 quick::Menu menu;assert(menu.init());menu.settings.motion=2;
 std::uint64_t now=1000000;
 for(unsigned lang=0;lang<8;++lang){
  l10n::select(lang+1,roms::Language::en);menu.settings.language=lang+1;
  for(auto page:{quick::Page::home,quick::Page::save,quick::Page::load,quick::Page::display,quick::Page::controls,quick::Page::audio,quick::Page::system,quick::Page::mapping,quick::Page::credits,quick::Page::touch}){
   menu.open_page(page);menu.animate(now+=400000);menu.draw();
   for(unsigned i=0;i<12;++i){menu.input(SCE_CTRL_DOWN);menu.animate(now+=10000);menu.draw();}
  }
  for(unsigned layout=0;layout<5;++layout){menu.settings.touch.layout=layout;menu.open_page(quick::Page::touch);menu.animate(now+=400000);menu.draw();}
  menu.draw_startup_error(false,0x12345678,33554432);
 }
 menu.shutdown();std::printf("%u translations, UTF-8 boundaries, exact ROM identity lookup, 8-language menu/editor navigation passed\n",checked);
}
