#include "crypto.h"
#include <windows.h>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <algorithm>

namespace tc {

static const uint64_t C = 0x1000003D1ULL; // 2^256 - P

static U256 u256(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    U256 r; r.w[0]=a; r.w[1]=b; r.w[2]=c; r.w[3]=d; return r;
}

const U256 FIELD_P = u256(0xFFFFFFFEFFFFFC2FULL, 0xFFFFFFFFFFFFFFFFULL, 0xFFFFFFFFFFFFFFFFULL, 0xFFFFFFFFFFFFFFFFULL);
const U256 CURVE_N = u256(0xBFD25E8CD0364141ULL, 0xBAAEDCE6AF48A03BULL, 0xFFFFFFFFFFFFFFFEULL, 0xFFFFFFFFFFFFFFFFULL);

int cmp(const U256& a, const U256& b) {
    for (int i = 3; i >= 0; --i) {
        if (a.w[i] < b.w[i]) return -1;
        if (a.w[i] > b.w[i]) return 1;
    }
    return 0;
}
bool isZero(const U256& a) { return (a.w[0]|a.w[1]|a.w[2]|a.w[3]) == 0; }

U256 fromHex(const std::string& hexIn) {
    std::string hex = hexIn;
    if (hex.size() >= 2 && hex[0]=='0' && (hex[1]=='x'||hex[1]=='X')) hex = hex.substr(2);
    while (hex.size() < 64) hex = "0" + hex;
    if (hex.size() > 64) hex = hex.substr(hex.size()-64);
    U256 r;
    for (int i = 0; i < 4; ++i) {
        std::string part = hex.substr(64 - (i+1)*16, 16);
        r.w[i] = strtoull(part.c_str(), nullptr, 16);
    }
    return r;
}
std::string toHex(const U256& a, int pad64) {
    char b[80];
    snprintf(b, sizeof(b), "%016llx%016llx%016llx%016llx",
        (unsigned long long)a.w[3], (unsigned long long)a.w[2],
        (unsigned long long)a.w[1], (unsigned long long)a.w[0]);
    std::string s(b);
    if (pad64 > 0 && (int)s.size() < pad64) s = std::string(pad64 - s.size(), '0') + s;
    return s;
}
U256 addU(const U256& a, const U256& b, uint64_t* carryOut = nullptr) {
    U256 r; unsigned __int128 c = 0;
    for (int i=0;i<4;i++){ unsigned __int128 t=(unsigned __int128)a.w[i]+b.w[i]+c; r.w[i]=(uint64_t)t; c=t>>64; }
    if (carryOut) *carryOut = (uint64_t)c;
    return r;
}
U256 subU(const U256& a, const U256& b, uint64_t* borrowOut = nullptr) {
    U256 r; unsigned __int128 borrow = 0;
    for (int i=0;i<4;i++){
        unsigned __int128 t = (unsigned __int128)a.w[i] - b.w[i] - borrow;
        r.w[i] = (uint64_t)t;
        borrow = (t >> 64) & 1;
    }
    if (borrowOut) *borrowOut = (uint64_t)borrow;
    return r;
}

static U256 addModP(const U256& a, const U256& b) {
    uint64_t carry = 0;
    U256 s = addU(a,b,&carry);
    if (carry) {
        // s + 2^256 == s + C (mod P)
        unsigned __int128 t = (unsigned __int128)s.w[0] + C; s.w[0]=(uint64_t)t; uint64_t c=t>>64;
        for (int i=1;i<4 && c;i++){ unsigned __int128 u=(unsigned __int128)s.w[i]+c; s.w[i]=(uint64_t)u; c=u>>64; }
    }
    if (cmp(s, FIELD_P) >= 0) s = subU(s, FIELD_P);
    return s;
}
static U256 subModP(const U256& a, const U256& b) {
    uint64_t borrow = 0;
    U256 d = subU(a,b,&borrow);
    if (borrow) d = addU(d, FIELD_P);
    return d;
}
static U256 mulModP(const U256& a, const U256& b) {
    uint64_t t[8] = {0,0,0,0,0,0,0,0};
    for (int i=0;i<4;i++){
        unsigned __int128 carry = 0;
        for (int j=0;j<4;j++){
            unsigned __int128 cur = (unsigned __int128)a.w[i]*b.w[j] + t[i+j] + carry;
            t[i+j] = (uint64_t)cur;
            carry = cur >> 64;
        }
        int k = i+4;
        while (carry && k < 8) {
            unsigned __int128 cur = (unsigned __int128)t[k] + carry;
            t[k] = (uint64_t)cur;
            carry = cur >> 64;
            k++;
        }
    }
    // reduce: r = t_lo + t_hi * C (mod P)
    uint64_t v[5] = {0,0,0,0,0};
    unsigned __int128 carry = 0;
    for (int i=0;i<4;i++){
        unsigned __int128 cur = (unsigned __int128)t[4+i]*C + carry;
        v[i] = (uint64_t)cur;
        carry = cur >> 64;
    }
    v[4] = (uint64_t)carry;
    U256 r; unsigned __int128 c = 0;
    for (int i=0;i<4;i++){
        unsigned __int128 cur = (unsigned __int128)t[i] + v[i] + c;
        r.w[i] = (uint64_t)cur;
        c = cur >> 64;
    }
    unsigned __int128 hi = (unsigned __int128)v[4] + c;
    while (hi) {
        unsigned __int128 cur = (unsigned __int128)(uint64_t)hi * C;
        uint64_t carry2 = 0;
        unsigned __int128 acc = (unsigned __int128)r.w[0] + (uint64_t)cur;
        r.w[0] = (uint64_t)acc; carry2 = (uint64_t)(acc>>64);
        for (int i=1;i<4;i++){
            acc = (unsigned __int128)r.w[i] + carry2;
            r.w[i] = (uint64_t)acc; carry2 = (uint64_t)(acc>>64);
        }
        hi = (cur >> 64) + carry2;
    }
    if (cmp(r, FIELD_P) >= 0) r = subU(r, FIELD_P);
    return r;
}
static U256 invModP(const U256& a) {
    U256 exp = subU(FIELD_P, u256(2,0,0,0));
    U256 result = u256(1,0,0,0);
    U256 base = a;
    for (int i=0;i<256;i++){
        if ((exp.w[i>>6] >> (i & 63)) & 1) result = mulModP(result, base);
        base = mulModP(base, base);
    }
    return result;
}
U256 reduceModN(const U256& a) {
    if (cmp(a, CURVE_N) >= 0) return subU(a, CURVE_N);
    return a;
}

// ---------------- EC points (affine) ----------------
Point generator() {
    Point p;
    p.x = fromHex("79BE667EF9DCBBAC55A06295CE870B07029BFCDB2DCE28D959F2815B16F81798");
    p.y = fromHex("483ADA7726A3C4655DA4FBFC0E1108A8FD17B448A68554199C47D08FFB10D4B8");
    p.inf = false;
    return p;
}
bool pointEq(const Point& a, const Point& b) {
    if (a.inf || b.inf) return a.inf && b.inf;
    return cmp(a.x,b.x)==0 && cmp(a.y,b.y)==0;
}
Point pointDbl(const Point& a) {
    if (a.inf || isZero(a.y)) { Point r; r.inf = true; return r; }
    U256 s = mulModP(a.x, a.x);
    s = addModP(s, s);           // 2x^2
    s = addModP(s, mulModP(a.x,a.x)); // 3x^2
    U256 den = addModP(a.y, a.y);     // 2y
    U256 lam = mulModP(s, invModP(den));
    U256 x3 = mulModP(lam, lam);
    x3 = subModP(x3, a.x);
    x3 = subModP(x3, a.x);
    U256 y3 = mulModP(lam, subModP(a.x, x3));
    y3 = subModP(y3, a.y);
    Point r; r.x=x3; r.y=y3; r.inf=false; return r;
}
Point pointAdd(const Point& a, const Point& b) {
    if (a.inf) return b;
    if (b.inf) return a;
    if (cmp(a.x,b.x)==0) {
        if (cmp(a.y,b.y)!=0 || isZero(a.y)) { Point r; r.inf=true; return r; }
        return pointDbl(a);
    }
    U256 lam = mulModP(subModP(b.y,a.y), invModP(subModP(b.x,a.x)));
    U256 x3 = subModP(subModP(mulModP(lam,lam), a.x), b.x);
    U256 y3 = subModP(mulModP(lam, subModP(a.x,x3)), a.y);
    Point r; r.x=x3; r.y=y3; r.inf=false; return r;
}
Point pointMul(const U256& k) {
    Point r; r.inf = true;
    Point base = generator();
    for (int i=255;i>=0;i--) {
        if (!r.inf) r = pointDbl(r);
        if ((k.w[i>>6] >> (i & 63)) & 1) r = pointAdd(r, base);
    }
    return r;
}

// ---------------- precomp ----------------
std::vector<PrecompPoint> g_precomp;

static void storePrecomp(int k, int b, const Point& p) {
    int slot = k / 8, i = k % 8;
    int idx = slot*2040 + i*255 + (b-1);
    PrecompPoint& q = g_precomp[idx];
    for (int j=0;j<8;j++) {
        q.x[j] = (uint32_t)(p.x.w[j>>1] >> ((j&1)*32));
        q.y[j] = (uint32_t)(p.y.w[j>>1] >> ((j&1)*32));
    }
}
static Point precompLoad(int k, int b) {
    int slot = k/8, i = k%8, idx = slot*2040 + i*255 + (b-1);
    Point p;
    for (int j=0;j<4;j++) {
        p.x.w[j] = ((uint64_t)g_precomp[idx].x[j*2+1] << 32) | g_precomp[idx].x[j*2];
        p.y.w[j] = ((uint64_t)g_precomp[idx].y[j*2+1] << 32) | g_precomp[idx].y[j*2];
    }
    p.inf = false;
    return p;
}
// The cache path is UTF-8 (constructed from the exe path). On Chinese Windows,
// plain fopen() interprets it as ANSI/GBK, which mangles the path and can create
// a file with a mojibake name in the parent directory. Use the wide API instead.
static FILE* fopenUtf8(const std::string& path, const wchar_t* mode) {
    int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    if (n <= 0) return nullptr;
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
    return _wfopen(w.c_str(), mode);
}

bool buildPrecomp(const std::string& cachePath) {
    g_precomp.resize(PRECOMP_COUNT);
    FILE* f = fopenUtf8(cachePath, L"rb");
    if (f) {
        size_t want = PRECOMP_COUNT * sizeof(PrecompPoint);
        size_t got = fread(g_precomp.data(), 1, want, f);
        fclose(f);
        if (got == want) {
            Point p = precompLoad(0,1);
            Point p255 = precompLoad(0,255);
            if (pointEq(p, generator()) && pointEq(p255, pointMul(fromHex("FF")))) return true;
        }
    }
    Point Pk = generator();
    for (int k=0;k<32;k++) {
        Point T = Pk;
        for (int b=1;b<=255;b++) { storePrecomp(k,b,T); T = pointAdd(T, Pk); }
        for (int j=0;j<8;j++) Pk = pointDbl(Pk);
    }
    // sanity
    if (!pointEq(precompLoad(0,1), generator())) return false;
    if (!pointEq(precompLoad(0,254), pointMul(fromHex("FE")))) return false;
    if (!pointEq(precompLoad(0,255), pointMul(fromHex("FF")))) return false;
    f = fopenUtf8(cachePath, L"wb");
    if (f) { fwrite(g_precomp.data(), 1, PRECOMP_COUNT*sizeof(PrecompPoint), f); fclose(f); }
    return true;
}

// ---------------- hashes ----------------
static uint32_t ROR32(uint32_t x, int n){ return (x>>n)|(x<<(32-n)); }
void sha256(const uint8_t* in, size_t len, uint8_t out[32]) {
    static const uint32_t K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    uint8_t block[64];
    size_t total = len;
    size_t off = 0;
    while (len >= 64) {
        memcpy(block, in + off, 64);
        uint32_t W[64];
        for (int i=0;i<16;i++) W[i] = ((uint32_t)block[i*4]<<24)|((uint32_t)block[i*4+1]<<16)|((uint32_t)block[i*4+2]<<8)|block[i*4+3];
        for (int i=16;i<64;i++){
            uint32_t s0 = ROR32(W[i-15],7)^ROR32(W[i-15],18)^(W[i-15]>>3);
            uint32_t s1 = ROR32(W[i-2],17)^ROR32(W[i-2],19)^(W[i-2]>>10);
            W[i] = W[i-16]+s0+W[i-7]+s1;
        }
        uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for (int i=0;i<64;i++){
            uint32_t S1 = ROR32(e,6)^ROR32(e,11)^ROR32(e,25);
            uint32_t ch = (e&f)^((~e)&g);
            uint32_t t1 = hh+S1+ch+K[i]+W[i];
            uint32_t S0 = ROR32(a,2)^ROR32(a,13)^ROR32(a,22);
            uint32_t maj = (a&b)^(a&c)^(b&c);
            uint32_t t2 = S0+maj;
            hh=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
        }
        h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
        len -= 64; off += 64;
    }
    uint8_t tail[128];
    memset(tail, 0, sizeof(tail));
    memcpy(tail, in + off, len);
    tail[len] = 0x80;
    size_t padded = (len + 1 + 8 + 63) / 64 * 64;
    uint64_t bits = (uint64_t)total * 8;
    for (int i=0;i<8;i++) tail[padded-1-i] = (uint8_t)(bits >> (i*8));
    for (size_t o=0;o<padded;o+=64){
        uint8_t* blk = tail + o;
        uint32_t W[64];
        for (int i=0;i<16;i++) W[i] = ((uint32_t)blk[i*4]<<24)|((uint32_t)blk[i*4+1]<<16)|((uint32_t)blk[i*4+2]<<8)|blk[i*4+3];
        for (int i=16;i<64;i++){
            uint32_t s0 = ROR32(W[i-15],7)^ROR32(W[i-15],18)^(W[i-15]>>3);
            uint32_t s1 = ROR32(W[i-2],17)^ROR32(W[i-2],19)^(W[i-2]>>10);
            W[i] = W[i-16]+s0+W[i-7]+s1;
        }
        uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for (int i=0;i<64;i++){
            uint32_t S1 = ROR32(e,6)^ROR32(e,11)^ROR32(e,25);
            uint32_t ch = (e&f)^((~e)&g);
            uint32_t t1 = hh+S1+ch+K[i]+W[i];
            uint32_t S0 = ROR32(a,2)^ROR32(a,13)^ROR32(a,22);
            uint32_t maj = (a&b)^(a&c)^(b&c);
            uint32_t t2 = S0+maj;
            hh=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
        }
        h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=hh;
    }
    for (int i=0;i<8;i++){
        out[i*4] = (uint8_t)(h[i]>>24); out[i*4+1]=(uint8_t)(h[i]>>16);
        out[i*4+2]=(uint8_t)(h[i]>>8); out[i*4+3]=(uint8_t)h[i];
    }
}

static const uint64_t KECCAK_RC[24] = {
    0x0000000000000001ULL,0x0000000000008082ULL,0x800000000000808aULL,0x8000000080008000ULL,
    0x000000000000808bULL,0x0000000080000001ULL,0x8000000080008081ULL,0x8000000000008009ULL,
    0x000000000000008aULL,0x0000000000000088ULL,0x0000000080008009ULL,0x000000008000000aULL,
    0x000000008000808bULL,0x800000000000008bULL,0x8000000000008089ULL,0x8000000000008003ULL,
    0x8000000000008002ULL,0x8000000000000080ULL,0x000000000000800aULL,0x800000008000000aULL,
    0x8000000080008081ULL,0x8000000000008080ULL,0x0000000080000001ULL,0x8000000080008008ULL};
static const int KECCAK_ROT[25] = {0,1,62,28,27,36,44,6,55,20,3,10,43,25,39,41,45,15,21,8,18,2,61,56,14};
static inline uint64_t ROL64(uint64_t x, int n){ return n? ((x<<n)|(x>>(64-n))) : x; }
static void keccakF(uint64_t st[25]) {
    for (int round=0; round<24; round++) {
        uint64_t C[5], D[5];
        for (int x=0;x<5;x++) C[x] = st[x]^st[x+5]^st[x+10]^st[x+15]^st[x+20];
        for (int x=0;x<5;x++) D[x] = C[(x+4)%5] ^ ROL64(C[(x+1)%5],1);
        for (int i=0;i<25;i++) st[i] ^= D[i%5];
        uint64_t B[25];
        for (int x=0;x<5;x++) for (int y=0;y<5;y++)
            B[y + 5*((2*x+3*y)%5)] = ROL64(st[x + 5*y], KECCAK_ROT[x + 5*y]);
        for (int x=0;x<5;x++) for (int y=0;y<5;y++)
            st[x + 5*y] = B[x + 5*y] ^ ((~B[(x+1)%5 + 5*y]) & B[(x+2)%5 + 5*y]);
        st[0] ^= KECCAK_RC[round];
    }
}
void keccak256(const uint8_t* in, size_t len, uint8_t out[32]) {
    uint64_t st[25] = {0};
    size_t rate = 136;
    size_t off = 0;
    while (len - off >= rate) {
        for (size_t i=0;i<rate;i+=8) {
            uint64_t v = 0;
            for (int j=7;j>=0;j--) v = (v<<8) | in[off+i+j];
            st[i/8] ^= v;
        }
        keccakF(st);
        off += rate;
    }
    uint8_t block[136];
    memset(block, 0, sizeof(block));
    memcpy(block, in + off, len - off);
    block[len - off] ^= 0x01;
    block[rate-1] ^= 0x80;
    for (size_t i=0;i<rate;i+=8) {
        uint64_t v = 0;
        for (int j=7;j>=0;j--) v = (v<<8) | block[i+j];
        st[i/8] ^= v;
    }
    keccakF(st);
    for (int i=0;i<32;i++) out[i] = (uint8_t)(st[i/8] >> ((i%8)*8));
}

static const char* B58 = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
std::string base58Encode(const uint8_t* data, size_t len) {
    int zeros = 0;
    while (zeros < (int)len && data[zeros] == 0) zeros++;
    std::vector<uint8_t> digits;
    digits.reserve(len*2);
    for (size_t i=zeros;i<len;i++) {
        int carry = data[i];
        for (size_t j=0;j<digits.size();j++) {
            carry += digits[j] << 8;
            digits[j] = carry % 58;
            carry /= 58;
        }
        while (carry) { digits.push_back(carry % 58); carry /= 58; }
    }
    std::string s;
    s.reserve(zeros + digits.size());
    for (int i=0;i<zeros;i++) s.push_back('1');
    for (int i=(int)digits.size()-1;i>=0;i--) s.push_back(B58[digits[i]]);
    return s;
}
std::string tronAddressFromPoint(const Point& p) {
    uint8_t pub[64];
    for (int i=0;i<32;i++){
        pub[i]    = (uint8_t)(p.x.w[3 - i/8] >> (8*(7 - i%8)));
        pub[32+i] = (uint8_t)(p.y.w[3 - i/8] >> (8*(7 - i%8)));
    }
    uint8_t h[32];
    keccak256(pub, 64, h);
    uint8_t body[21];
    body[0] = 0x41;
    memcpy(body+1, h+12, 20);
    uint8_t h1[32], h2[32];
    sha256(body, 21, h1);
    sha256(h1, 32, h2);
    uint8_t full[25];
    memcpy(full, body, 21);
    memcpy(full+21, h2, 4);
    return base58Encode(full, 25);
}
bool verifyKey(const U256& priv, const uint8_t foundHash[20], std::string& outAddress) {
    Point p = pointMul(priv);
    if (p.inf) return false;
    uint8_t pub[64];
    for (int i=0;i<32;i++){
        pub[i]    = (uint8_t)(p.x.w[3 - i/8] >> (8*(7 - i%8)));
        pub[32+i] = (uint8_t)(p.y.w[3 - i/8] >> (8*(7 - i%8)));
    }
    uint8_t h[32];
    keccak256(pub, 64, h);
    if (memcmp(h+12, foundHash, 20) != 0) return false;
    outAddress = tronAddressFromPoint(p);
    return true;
}

bool secureRandom32(uint8_t out[32]) {
    HMODULE h = LoadLibraryA("bcrypt.dll");
    if (!h) return false;
    typedef LONG (WINAPI *BCryptGenRandomFn)(void*, unsigned char*, unsigned long, unsigned long);
    BCryptGenRandomFn fn = (BCryptGenRandomFn)GetProcAddress(h, "BCryptGenRandom");
    if (!fn) { FreeLibrary(h); return false; }
    LONG st = fn(nullptr, out, 32, 0x00000002); // BCRYPT_USE_SYSTEM_PREFERRED_RNG
    FreeLibrary(h);
    return st == 0;
}

} // namespace tc
