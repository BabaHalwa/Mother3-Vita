// SPDX-License-Identifier: GPL-2.0-only
#include "rom_variants.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <zlib.h>
extern "C" {
#include "third_party/sha256/sha256.h"
}
namespace roms {
const Variant* active=nullptr;
const Variant variants[16]={
#include "rom_variants.inc"
};
const Variant* lookup(std::uint32_t crc,std::size_t size,const char* hash) {
 for(const auto& v:variants)if(v.crc==crc&&v.size==size&&!std::strcmp(v.sha256,hash))return &v;
 return nullptr;
}
const Variant* identify(const char* path,Fingerprint& out) {
 out={};auto* file=std::fopen(path,"rb");if(!file)return nullptr;
 SHA256_CTX ctx;sha256_init(&ctx);std::array<unsigned char,64*1024> chunk;
 while(const auto n=std::fread(chunk.data(),1,chunk.size(),file)){
  if(!out.size&&n>=0xc0){unsigned checksum=0x19;for(unsigned i=0xa0;i<0xbd;++i)checksum+=chunk[i];
   out.valid_header=chunk[0xb2]==0x96 && (unsigned char)(-checksum)==chunk[0xbd];}
  out.crc=crc32(out.crc,chunk.data(),n);sha256_update(&ctx,chunk.data(),n);out.size+=n;
  if(out.size>64*1024*1024)break;
 }
 const bool ok=!std::ferror(file)&&std::feof(file);std::fclose(file);
 unsigned char digest[32];sha256_final(&ctx,digest);
 for(unsigned i=0;i<32;++i)std::sprintf(out.sha256+i*2,"%02x",digest[i]);
 return ok&&out.valid_header?lookup(out.crc,out.size,out.sha256):nullptr;
}
const char* progress_root(const Variant& v){
 static char path[192];
 if(v.crc==0xe73b0f7du)return "ux0:data/mother3";
 std::snprintf(path,sizeof path,"ux0:data/mother3/variants/%s",v.id);return path;
}
}
