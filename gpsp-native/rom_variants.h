// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
#include <cstddef>
namespace roms {
enum class Language:unsigned { en,es,fr,de,pt_BR,it,pl,ru };
struct Variant {
 const char* id;Language language;const char* version;bool hq;
 std::uint32_t crc;const char* sha256;std::size_t size;unsigned profile;
};
enum class DetectionFailure { none, open, read, header, size, crc32, sha256 };
struct Fingerprint {std::uint32_t crc=0;std::size_t size=0;char sha256[65]{};bool valid_header=false;DetectionFailure failure=DetectionFailure::none;};
const char* failure_name(DetectionFailure failure);
extern const Variant variants[16];
const Variant* identify(const char* file,Fingerprint& fingerprint);
const Variant* lookup(std::uint32_t crc,std::size_t size,const char* sha256);
extern const Variant* active;
const char* progress_root(const Variant& variant);
}
