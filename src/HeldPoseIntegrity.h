#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <fstream>

#pragma comment(lib,"bcrypt.lib")

namespace punchy::models {
// A manual update may keep old pose files. Check once on the open bank
// stream, outside the render path. A bad match disables only the bridge.
inline bool matchesBank(std::ifstream& file,std::array<unsigned char,32> const& expected) noexcept try {
    file.clear();
    file.seekg(0,std::ios::end);
    auto remaining=std::streamoff(file.tellg());
    if (remaining<=0 || remaining>64*1024*1024) return false;
    file.seekg(0);
    struct Hash {
        BCRYPT_HASH_HANDLE handle{};
        ~Hash() { if (handle) BCryptDestroyHash(handle); }
    } hash;
    if (BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&hash.handle,nullptr,0,nullptr,0,0)!=0) return false;
    std::array<unsigned char,16384> buffer;
    while (remaining>0) {
        auto n=std::min(remaining,std::streamoff(buffer.size()));
        file.read(reinterpret_cast<char*>(buffer.data()),n);
        if (file.gcount()!=n || BCryptHashData(hash.handle,buffer.data(),ULONG(n),0)!=0) return false;
        remaining-=n;
    }
    std::array<unsigned char,32> actual{};
    return BCryptFinishHash(hash.handle,actual.data(),ULONG(actual.size()),0)==0 && actual==expected;
} catch (...) {return false;}
}
