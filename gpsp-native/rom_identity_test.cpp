// SPDX-License-Identifier: GPL-2.0-only
#include "rom_variants.h"
#include <cassert>
#include <cstdio>
#include <cstring>
extern "C" {
#include "third_party/sha256/sha256.h"
}
int main(int argc,char** argv){
 SHA256_CTX hash;unsigned char digest[32];char hex[65]{};
 sha256_init(&hash);sha256_update(&hash,reinterpret_cast<const unsigned char*>("abc"),3);sha256_final(&hash,digest);
 for(unsigned i=0;i<32;++i)std::sprintf(hex+i*2,"%02x",digest[i]);
 assert(!std::strcmp(hex,"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
 assert(argc>1);
 for(int i=1;i<argc;++i){
  roms::Fingerprint f;const auto* v=roms::identify(argv[i],f);
  if(!v)std::fprintf(stderr,"rejected=%s reason=%s crc=%08x sha256=%s bytes=%u header=%u\n",argv[i],roms::failure_name(f.failure),f.crc,f.sha256,unsigned(f.size),unsigned(f.valid_header));
  assert(v&&f.valid_header&&f.failure==roms::DetectionFailure::none);
  std::printf("%s crc=%08x sha256=%s bytes=%u profile=%u\n",v->id,f.crc,f.sha256,unsigned(f.size),v->profile);
 }
 for(const auto& v:roms::variants){
  assert(roms::lookup(v.crc,v.size,v.sha256)==&v);
  assert(!roms::lookup(v.crc,v.size,"wrong SHA-256"));
  assert(!roms::lookup(v.crc^1,v.size,v.sha256));
  assert(!roms::lookup(v.crc,v.size-1,v.sha256));
 }
 roms::Fingerprint missing;
 assert(!roms::identify("missing-rom-validation-fixture.gba",missing)&&missing.failure==roms::DetectionFailure::open);
}
