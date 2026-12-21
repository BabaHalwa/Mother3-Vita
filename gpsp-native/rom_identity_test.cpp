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
 for(int i=1;i<argc;++i){roms::Fingerprint f;const auto* v=roms::identify(argv[i],f);assert(v&&f.valid_header);std::printf("%s crc=%08x bytes=%u profile=%u\n",v->id,f.crc,unsigned(f.size),v->profile);}
}
