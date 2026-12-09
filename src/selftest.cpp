#include "crypto.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <chrono>

static std::string hex(const uint8_t* p, size_t n){ std::string s; char b[3]; for(size_t i=0;i<n;i++){ snprintf(b,3,"%02x",p[i]); s+=b; } return s; }

int main() {
    int fails = 0;
    // sha256("abc")
    uint8_t h[32];
    tc::sha256((const uint8_t*)"abc", 3, h);
    std::string hh = hex(h,32);
    printf("sha256(abc) = %s %s\n", hh.c_str(), hh=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"?"OK":"FAIL"); if(hh!="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") fails++;
    // keccak256("")
    tc::keccak256((const uint8_t*)"", 0, h);
    hh = hex(h,32);
    printf("keccak256()  = %s %s\n", hh.c_str(), hh=="c5d2460186f7233c927e7db2dcc703c0e500b653ca82273b7bfad8045d85a470"?"OK":"FAIL"); if(hh!="c5d2460186f7233c927e7db2dcc703c0e500b653ca82273b7bfad8045d85a470") fails++;
    // point mul: 1*G == G, 2*G == dbl(G)
    U256 one = tc::fromHex("01");
    tc::Point G = tc::generator();
    printf("1*G==G: %s\n", tc::pointEq(tc::pointMul(one), G)?"OK":"FAIL");
    printf("2*G==dbl: %s\n", tc::pointEq(tc::pointMul(tc::fromHex("02")), tc::pointDbl(G))?"OK":"FAIL");
    // known sample: key -> address
    std::string key = "52fca75eef36230ef6b537de50fbbb1cdafc70c71daea1e3c60fdba77f81d083";
    std::string expect = "TAdjSFityKgdcGewvvVupcQZ1EAmfBCDEF";
    tc::Point p = tc::pointMul(tc::fromHex(key));
    std::string addr = tc::tronAddressFromPoint(p);
    printf("sample address = %s %s\n", addr.c_str(), addr==expect?"OK":"FAIL"); if(addr!=expect) fails++;
    // verifyKey with payload
    uint8_t pub[64];
    for (int i=0;i<32;i++){ pub[i]=(uint8_t)(p.x.w[3-i/8]>>(8*(7-i%8))); pub[32+i]=(uint8_t)(p.y.w[3-i/8]>>(8*(7-i%8))); }
    uint8_t kh[32]; tc::keccak256(pub,64,kh);
    std::string va; bool ok = tc::verifyKey(tc::fromHex(key), kh+12, va);
    printf("verifyKey: %s (%s)\n", ok?"OK":"FAIL", va.c_str()); if(!ok||va!=expect) fails++;
    // RNG
    uint8_t r1[32], r2[32]; tc::secureRandom32(r1); tc::secureRandom32(r2);
    printf("RNG: %s\n", memcmp(r1,r2,32)!=0?"OK":"FAIL");
    // precomp
    auto t0 = std::chrono::steady_clock::now();
    bool pc = tc::buildPrecomp("precomp.bin");
    auto t1 = std::chrono::steady_clock::now();
    double sec = std::chrono::duration<double>(t1-t0).count();
    printf("precomp: %s time=%.3fs count=%zu\n", pc?"OK":"FAIL", sec, tc::g_precomp.size());
    if(!pc) fails++;
    printf(fails==0?"ALL TESTS PASSED\n":"FAILURES: %d\n", fails);
    return fails==0?0:1;
}
