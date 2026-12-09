#ifndef TRON_CRYPTO_H
#define TRON_CRYPTO_H
#include <cstdint>
#include <string>
#include <vector>

// 256-bit unsigned integer, little-endian 64-bit limbs.
struct U256 { uint64_t w[4]; };

namespace tc {

extern const U256 FIELD_P; // secp256k1 field prime
extern const U256 CURVE_N; // secp256k1 group order

int  cmp(const U256& a, const U256& b);
bool isZero(const U256& a);
U256 fromHex(const std::string& hex);       // "0x..." or plain
std::string toHex(const U256& a, int pad64 = 64);
U256 reduceModN(const U256& a);             // a mod CURVE_N (a < 2^256)

struct Point { U256 x; U256 y; bool inf = false; };
Point generator();
bool  pointEq(const Point& a, const Point& b);
Point pointDbl(const Point& a);
Point pointAdd(const Point& a, const Point& b);
Point pointMul(const U256& k);              // k*G

// Precomputed table used by the OpenCL kernel: 8160 affine points (64 bytes each).
// Layout: index = slot*2040 + i*255 + (b-1), value = b * 256^(8*slot+i) * G, slot=0..3, i=0..7, b=1..254.
constexpr int PRECOMP_COUNT = 8160;
struct PrecompPoint { uint32_t x[8]; uint32_t y[8]; }; // little-endian limbs, matches kernel 'point'
extern std::vector<PrecompPoint> g_precomp;
bool buildPrecomp(const std::string& cachePath); // loads or generates table

// Hashes / encoding
void keccak256(const uint8_t* in, size_t len, uint8_t out[32]);
void sha256(const uint8_t* in, size_t len, uint8_t out[32]);
std::string base58Encode(const uint8_t* data, size_t len);
std::string tronAddressFromPoint(const Point& p);
bool verifyKey(const U256& priv, const uint8_t foundHash[20], std::string& outAddress);

// RNG
bool secureRandom32(uint8_t out[32]);

} // namespace tc
#endif
