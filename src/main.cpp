// tron-vanity: clean OpenCL TRON vanity address generator
//  - no network code at all
//  - private key base comes from Windows CSPRNG (BCryptGenRandom), 256-bit
//  - every found key is independently re-derived and verified on CPU before output
#include <windows.h>
#include "ocl.h"
#include "crypto.h"
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include <string>
#include <vector>
#include <chrono>
#include <atomic>
#include <algorithm>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <utility>

#ifdef TRON_EMBED_KERNEL
#include "kernel_embed.h"
#endif

static std::atomic<bool> g_stop(false);
static BOOL WINAPI ctrlHandler(DWORD) { g_stop = true; return TRUE; }

struct Options {
    std::string mode = "lianhao";
    int hou = 6;
    int qian = 0;
    std::string patternFile;
    std::vector<std::string> patterns;
    std::string prefix, suffix;
    int device = 0;
    int inverseSize = 255;
    int inverseMultiple = 4096;
    int localWork = 64;
    std::string output;
    bool outputExplicit = false;
    long long maxHits = 0;
    int batch = 16;
    bool listOnly = false;
    int alsoSeq = 0;
    int lianhaoIgnoreCaseHou = 0;
    std::string matchFile;
    int matchQian = 0, matchHou = 0;
    std::vector<std::string> matchPatterns;
    bool matchIgnoreCase = false;
    bool combo = false;
    std::string configPath;
};

static void printfU(const char* fmt, ...);

static void usage(const char* exe) {
    printfU("tron-vanity - clean TRON (波场) GPU vanity address generator\n\n");
    printfU("Usage:\n");
    printfU("  %s --mode lianhao --hou 6                 # 尾号 6 位相同（6A，含更高连号；同时统计 6 位顺子）\n", exe);
    printfU("  --lianhao-ignore-case-hou N  忽略大小写连号的独立阈值（混合大小写另存 NA不区分大小写字母地址.txt）；旧 --lianhao-ignore-case = 阈值取 --hou\n");
    printfU("  %s --mode shunzi  --hou 6                 # 尾号 6 位顺子（Base58 序号连续）\n", exe);
    printfU("  %s --mode match --file list.txt --qian 3 --hou 4   # 仿首3尾4（'?'为通配）\n", exe);
    printfU("  %s --mode match --prefix TABC --suffix XYZ  # 直接给前后缀（'?'通配）\n", exe);
    printfU("\nOptions:\n");
    printfU("  --device N           GPU index (default 0)\n");
    printfU("  --inverse-size N     kernel inverse batch (default 255)\n");
    printfU("  --inverse-multiple N points = inverse-size * N (default 4096)\n");
    printfU("  --local N            local work size (default 64)\n");
    printfU("  --output FILE        write ALL hits to one file (default: auto-categorized files)\n");
    printfU("  --max-hits N         stop after N hits (0 = unlimited)\n");
    printfU("  --batch N            rounds queued per host sync (default 16)\n");
    printfU("  --list               list GPU devices and exit\n");
    printfU("  --help\n\n");
    printfU("Security: this program has NO network code; private keys are generated from\n");
    printfU("Windows CSPRNG and every hit is verified on CPU before being written out.\n");
}

static bool parseArgs(int argc, char** argv, Options& o) {
    bool legacyLianCI = false, ciHouFlag = false;
    for (int i=1;i<argc;i++) {
        std::string a = argv[i];
        auto need = [&](const char* name) -> const char* {
            if (i+1 >= argc) { fprintf(stderr,"missing value for %s\n", name); exit(1); }
            return argv[++i];
        };
        if (a=="--help" || a=="-h") { usage(argv[0]); exit(0); }
        else if (a=="--list") o.listOnly = true;
        else if (a=="--mode") o.mode = need("--mode");
        else if (a=="--hou") o.hou = atoi(need("--hou"));
        else if (a=="--qian") o.qian = atoi(need("--qian"));
        else if (a=="--file") o.patternFile = need("--file");
        else if (a=="--prefix") o.prefix = need("--prefix");
        else if (a=="--suffix") o.suffix = need("--suffix");
        else if (a=="--device") o.device = atoi(need("--device"));
        else if (a=="--inverse-size") o.inverseSize = atoi(need("--inverse-size"));
        else if (a=="--inverse-multiple") o.inverseMultiple = atoi(need("--inverse-multiple"));
        else if (a=="--local") o.localWork = atoi(need("--local"));
        else if (a=="--output") { o.output = need("--output"); o.outputExplicit = true; }
        else if (a=="--max-hits") o.maxHits = atoll(need("--max-hits"));
        else if (a=="--batch") o.batch = atoi(need("--batch"));
        else if (a=="--lianhao-ignore-case-hou") { o.lianhaoIgnoreCaseHou = atoi(need("--lianhao-ignore-case-hou")); ciHouFlag = true; }
        else if (a=="--lianhao-ignore-case") legacyLianCI = true;
        else if (a=="--config") o.configPath = need("--config");
        else { fprintf(stderr,"unknown argument: %s\n", a.c_str()); return false; }
    }
    if (o.mode != "lianhao" && o.mode != "shunzi" && o.mode != "match") {
        fprintf(stderr,"bad --mode (lianhao|shunzi|match)\n"); return false;
    }
    if (legacyLianCI && !ciHouFlag) o.lianhaoIgnoreCaseHou = o.hou; // legacy flag: threshold = hou
    if (o.lianhaoIgnoreCaseHou < 0 || o.lianhaoIgnoreCaseHou > 33) { fprintf(stderr,"bad --lianhao-ignore-case-hou\n"); return false; }
    if (o.hou < 1 || o.hou > 30) { fprintf(stderr,"bad --hou\n"); return false; }
    if (o.inverseSize < 2 || o.inverseSize > 1024) { fprintf(stderr,"bad --inverse-size\n"); return false; }
    if (o.inverseMultiple < 1 || o.inverseMultiple > 65536) { fprintf(stderr,"bad --inverse-multiple\n"); return false; }
    if (o.batch < 1 || o.batch > 64) { fprintf(stderr,"bad --batch (1-64)\n"); return false; }
    if (o.mode == "match") {
        if (!o.prefix.empty() || !o.suffix.empty()) {
            o.patterns.push_back(o.prefix + o.suffix);
            o.qian = (int)o.prefix.size();
            o.hou = (int)o.suffix.size();
            if (o.qian + o.hou == 0) { fprintf(stderr,"empty prefix/suffix\n"); return false; }
        } else if (!o.patternFile.empty()) {
            FILE* f = fopen(o.patternFile.c_str(), "rb");
            if (!f) { fprintf(stderr,"cannot open pattern file: %s\n", o.patternFile.c_str()); return false; }
            char line[512];
            while (fgets(line, sizeof(line), f)) {
                std::string s(line);
                while (!s.empty() && (s.back()=='\r'||s.back()=='\n'||s.back()==' '||s.back()=='\t')) s.pop_back();
                while (!s.empty() && (s.front()==' '||s.front()=='\t')) s.erase(s.begin());
                if (!s.empty()) o.patterns.push_back(s);
            }
            fclose(f);
            if (o.patterns.empty()) { fprintf(stderr,"pattern file is empty\n"); return false; }
            if (o.qian < 0 || o.hou < 1 || o.qian + o.hou > 34) { fprintf(stderr,"bad --qian/--hou\n"); return false; }
            for (auto& p : o.patterns) {
                if ((int)p.size() < o.qian + o.hou) { fprintf(stderr,"pattern too short: %s\n", p.c_str()); return false; }
                if (o.qian + o.hou > (int)p.size()) { fprintf(stderr,"pattern too short: %s\n", p.c_str()); return false; }
            }
        } else { fprintf(stderr,"match mode needs --file or --prefix/--suffix\n"); return false; }
        if (o.patterns.size() > 255) { fprintf(stderr,"too many patterns (max 255)\n"); return false; }
    }
    return true;
}

// ------------------------------------------------------------------
struct Gpu {
    cl_device_id dev = nullptr;
    cl_context ctx = nullptr;
    cl_command_queue queue = nullptr;
    cl_program program = nullptr;
    cl_kernel kInit = nullptr, kInv = nullptr, kIter = nullptr, kScore = nullptr;
    cl_mem memPrecomp = nullptr, memDelta = nullptr, memInverse = nullptr, memLambda = nullptr, memResult = nullptr, memPats = nullptr;
    size_t size = 0;
    cl_ulong4 seed{};
    U256 seedU{};
    uint64_t round = 0;
    bool matchMode = false;
};

struct ResultEntry { cl_uint found; cl_uint foundId; cl_uchar hash[20]; };

static void die(const char* msg, cl_int err = 0) {
    if (err) fprintf(stderr, "ERROR: %s (%s)\n", msg, oclErr(err).c_str());
    else fprintf(stderr, "ERROR: %s\n", msg);
    exit(1);
}
static void check(cl_int err, const char* msg) { if (err != CL_SUCCESS) die(msg, err); }

static std::string readKernelSource() {
#ifdef TRON_EMBED_KERNEL
    return std::string(TRON_KERNEL_SRC);
#else
    const char* cands[] = {"kernel/tron.cl", "../kernel/tron.cl", "tron.cl"};
    for (auto c : cands) {
        FILE* f = fopen(c, "rb");
        if (f) { fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET); std::string s(n,0); fread(&s[0],1,n,f); fclose(f); return s; }
    }
    die("cannot find kernel/tron.cl");
    return "";
#endif
}

static std::wstring utf8ToWide(const std::string& s);
static std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
// Use the wide API: GetModuleFileNameA returns ANSI(GBK) bytes on Chinese Windows,
// which must NOT be treated as UTF-8. Wide API + explicit UTF-8 conversion is safe.
static std::string exeDir() {
    wchar_t buf[32768] = {0};
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf)/sizeof(buf[0])));
    if (n == 0) return ".";
    std::wstring w(buf, n);
    size_t p = w.find_last_of(L"\\/");
    if (p != std::wstring::npos) w = w.substr(0, p);
    std::string s = wideToUtf8(w);
    return s.empty() ? "." : s;
}
static bool isAbsPath(const std::string& p) {
    if (p.size() >= 2 && p[1] == ':') return true;
    if (!p.empty() && (p[0] == '\\' || p[0] == '/')) return true;
    return false;
}
static std::string resolvePath(const std::string& p) {
    if (isAbsPath(p)) return p;
    return exeDir() + "\\" + p;
}



static const char* B58A = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
static int b58Index(char c) { const char* p = strchr(B58A, c); return p ? (int)(p - B58A) : -1; }
static int trailSameCount(const std::string& a) {
    char c = a[33]; int n = 1;
    for (int i = 32; i >= 0 && n < 33; --i) { if (a[i] == c) n++; else break; }
    return n;
}
static char asciiFoldChar(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
static int trailSameCountCI(const std::string& a) {
    char c = asciiFoldChar(a[33]); int n = 1;
    for (int i = 32; i >= 0 && n < 33; --i) { if (asciiFoldChar(a[i]) == c) n++; else break; }
    return n;
}
static bool hasMixedCaseRun(const std::string& a, int n) {
    bool up = false, lo = false;
    for (int i = 34 - n; i < 34; ++i) {
        char c = a[i];
        if (c >= 'A' && c <= 'Z') up = true;
        else if (c >= 'a' && c <= 'z') lo = true;
    }
    return up && lo;
}
static std::string lianCategoryName(int n, const std::string& a) {
    char c = a[33];
    if (c >= '0' && c <= '9') return std::to_string(n) + "A数字地址.txt";
    bool up = false, lo = false;
    for (int i = 34 - n; i < 34; ++i) {
        char x = a[i];
        if (x >= 'A' && x <= 'Z') up = true;
        else if (x >= 'a' && x <= 'z') lo = true;
    }
    if (up && lo) return std::to_string(n) + "A不区分大小写字母地址.txt";
    return std::to_string(n) + "A字母地址.txt";
}
static int trailSeqCount(const std::string& a) {
    int last = b58Index(a[33]);
    if (last < 0) return 1;
    int n = 1;
    for (int i = 1; i < 34; ++i) { if (b58Index(a[33 - i]) == last - i) n++; else break; }
    return n;
}
static std::string categorizeFile(const Options& o, const std::string& addr) {
    if (o.mode == "lianhao") {
        int n = trailSameCount(addr);
        int ci = trailSameCountCI(addr);
        bool ciq = o.lianhaoIgnoreCaseHou > 0 && ci >= o.lianhaoIgnoreCaseHou && hasMixedCaseRun(addr, ci);
        int s = trailSeqCount(addr);
        // combined mode: lianhao runs also detect N-digit ascending sequences
        if (s >= o.hou && s > n && !ciq) return std::to_string(s) + "位顺子地址.txt";
        if (ciq) return std::to_string(ci) + "A不区分大小写字母地址.txt";
        return lianCategoryName(n, addr);
    }
    if (o.mode == "shunzi") {
        int n = trailSeqCount(addr);
        return std::to_string(n) + "位顺子地址.txt";
    }
    if (!o.patternFile.empty()) return "高仿地址.txt";
    return "自定义地址.txt";
}
static std::wstring utf8ToWide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n : 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}
static bool appendUtf8File(const std::string& path, const std::string& line) {
    std::wstring wp = utf8ToWide(path);
    HANDLE h = CreateFileW(wp.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(h, line.data(), (DWORD)line.size(), &written, nullptr);
    CloseHandle(h);
    return ok && written == (DWORD)line.size();
}
static std::string nowString() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    char buf[64];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
             (int)st.wYear, (int)st.wMonth, (int)st.wDay,
             (int)st.wHour, (int)st.wMinute, (int)st.wSecond);
    return std::string(buf);
}
static void printU(const char* s) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (h && h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &mode)) {
        std::wstring w = utf8ToWide(s);
        DWORD written = 0;
        WriteConsoleW(h, w.c_str(), (DWORD)(w.size() - 1), &written, nullptr);
        return;
    }
    fputs(s, stdout);
    fflush(stdout);
}
static void printfU(const char* fmt, ...) {
    char buf[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    printU(buf);
}

// ---------- asynchronous console output ----------
// The GPU loop must never block on console I/O: if the user selects text in the
// console (QuickEdit) or the output pipe stalls, a blocking printf() would freeze
// the whole search. A dedicated printer thread absorbs that stall; the search
// keeps running and the latest progress line is always overwritten.
static std::mutex g_outMu;
static std::condition_variable g_outCv;
static std::deque<std::string> g_outMsgs;
static std::string g_outProgress;
static bool g_outStop = false;
static std::thread g_outThread;

static void outWorker() {
    for (;;) {
        std::string s;
        bool quit = false;
        {
            std::unique_lock<std::mutex> lk(g_outMu);
            g_outCv.wait(lk, []{ return g_outStop || !g_outMsgs.empty() || !g_outProgress.empty(); });
            if (!g_outMsgs.empty()) { s = std::move(g_outMsgs.front()); g_outMsgs.pop_front(); }
            else if (!g_outProgress.empty()) { s = std::move(g_outProgress); g_outProgress.clear(); }
            else if (g_outStop) quit = true;
        }
        if (quit) return;
        if (!s.empty()) printU(s.c_str());
    }
}
static void outStart() {
    { std::lock_guard<std::mutex> lk(g_outMu); g_outStop = false; }
    g_outThread = std::thread(outWorker);
}
static void outMsg(const std::string& s) {
    { std::lock_guard<std::mutex> lk(g_outMu); if (g_outMsgs.size() < 512) g_outMsgs.push_back(s); }
    g_outCv.notify_one();
}
static void outProgress(const std::string& s) {
    { std::lock_guard<std::mutex> lk(g_outMu); g_outProgress = s; }
    g_outCv.notify_one();
}
static void outStop() {
    { std::lock_guard<std::mutex> lk(g_outMu); g_outStop = true; }
    g_outCv.notify_all();
    // Detach: if the console is blocked, joining here would hang the process.
    if (g_outThread.joinable()) g_outThread.detach();
}
static bool writeUtf8FileOverwrite(const std::string& path, const std::string& content) {
    std::wstring wp = utf8ToWide(path);
    HANDLE h = CreateFileW(wp.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(h, content.data(), (DWORD)content.size(), &written, nullptr);
    CloseHandle(h);
    return ok && written == (DWORD)content.size();
}


// ---------------- config-file support ----------------
static bool fileExistsU8(const std::string& path) {
    std::wstring w = utf8ToWide(path);
    return GetFileAttributesW(w.c_str()) != INVALID_FILE_ATTRIBUTES;
}
static bool readUtf8File(const std::string& path, std::string& out) {
    std::wstring w = utf8ToWide(path);
    HANDLE h = CreateFileW(w.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz)) { CloseHandle(h); return false; }
    out.resize((size_t)sz.QuadPart);
    DWORD got = 0;
    BOOL ok = ReadFile(h, out.data(), (DWORD)out.size(), &got, nullptr);
    CloseHandle(h);
    if (!ok) return false;
    out.resize(got);
    return true;
}
static std::string trimU8(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a]==' '||s[a]=='\t'||s[a]=='\r'||s[a]=='\n')) a++;
    while (b > a && (s[b-1]==' '||s[b-1]=='\t'||s[b-1]=='\r'||s[b-1]=='\n')) b--;
    return s.substr(a, b-a);
}
static std::vector<std::pair<std::string,std::string>> parseKV(const std::string& text) {
    std::vector<std::pair<std::string,std::string>> res;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        std::string line = text.substr(pos, nl==std::string::npos ? std::string::npos : nl-pos);
        pos = (nl==std::string::npos) ? text.size()+1 : nl+1;
        line = trimU8(line);
        if (line.empty() || line[0]=='#' || line[0]==';' || line[0]=='[') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trimU8(line.substr(0,eq));
        std::string v = trimU8(line.substr(eq+1));
        for (auto& c : k) c = (char)tolower((unsigned char)c);
        size_t cm = v.find_first_of("#;");
        if (cm != std::string::npos) v = trimU8(v.substr(0,cm));
        res.push_back({k,v});
    }
    return res;
}
static std::string kvGet(const std::vector<std::pair<std::string,std::string>>& kv, const std::string& key) {
    for (auto& x : kv) if (x.first == key) return x.second;
    return "";
}
static bool loadMainConfig(const std::string& path, Options& o, std::string& err) {
    std::string text;
    if (!readUtf8File(path, text)) { err = "cannot read " + path; return false; }
    auto kv = parseKV(text);
    o.hou = 0;
    o.alsoSeq = 0;
    bool legacyLianCI = false, ciHouSeen = false;
    for (auto& x : kv) {
        const std::string& k = x.first;
        const std::string& v = x.second;
        if (k == "device") o.device = atoi(v.c_str());
        else if (k == "inverse_size") o.inverseSize = atoi(v.c_str());
        else if (k == "inverse_multiple") o.inverseMultiple = atoi(v.c_str());
        else if (k == "batch") o.batch = atoi(v.c_str());
        else if (k == "local") o.localWork = atoi(v.c_str());
        else if (k == "max_hits") o.maxHits = atoll(v.c_str());
        else if (k == "output") { o.output = v; o.outputExplicit = !v.empty(); }
        else if (k == "lianhao_hou") o.hou = atoi(v.c_str());
        else if (k == "lianhao_ignore_case_hou") { o.lianhaoIgnoreCaseHou = atoi(v.c_str()); ciHouSeen = true; }
        else if (k == "lianhao_ignore_case") legacyLianCI = (v == "1" || v == "true" || v == "yes" || v == "on");
        else if (k == "shunzi_hou") o.alsoSeq = atoi(v.c_str());
    }
    if (!ciHouSeen && legacyLianCI && o.lianhaoIgnoreCaseHou == 0) o.lianhaoIgnoreCaseHou = o.hou; // 1.1.3 backward compatibility
    if (o.hou < 0 || o.hou > 33) { err = "lianhao_hou must be 0..33"; return false; }
    if (o.lianhaoIgnoreCaseHou < 0 || o.lianhaoIgnoreCaseHou > 33) { err = "lianhao_ignore_case_hou must be 0..33"; return false; }
    if (o.alsoSeq < 0 || o.alsoSeq > 33) { err = "shunzi_hou must be 0..33"; return false; }
    if (o.inverseMultiple < 1 || o.inverseMultiple > 65536) { err = "inverse_multiple out of range"; return false; }
    if (o.batch < 1 || o.batch > 64) { err = "batch out of range"; return false; }
    return true;
}
static bool loadMatchConfig(const std::string& path, Options& o, std::string& err) {
    std::string text;
    if (!readUtf8File(path, text)) { err = "cannot read " + path; return false; }
    auto kv = parseKV(text);
    std::string file = kvGet(kv, "file");
    std::string prefix = kvGet(kv, "prefix");
    std::string suffix = kvGet(kv, "suffix");
    int qian = atoi(kvGet(kv, "qian").c_str());
    int hou  = atoi(kvGet(kv, "hou").c_str());
    std::string ic = kvGet(kv, "ignore_case");
    o.matchIgnoreCase = (ic == "1" || ic == "true" || ic == "yes" || ic == "on");
    o.matchPatterns.clear();
    o.matchFile.clear();
    if (!file.empty()) {
        if (qian < 0 || hou < 1 || qian + hou > 34) { err = "match.txt: qian/hou invalid for file mode"; return false; }
        std::string fp = file;
        if (!(fp.size() >= 2 && fp[1] == ':')) fp = exeDir() + "\\" + fp;
        std::string pt;
        if (!readUtf8File(fp, pt)) { err = "cannot read match pattern file: " + fp; return false; }
        size_t pos = 0;
        while (pos <= pt.size()) {
            size_t nl = pt.find('\n', pos);
            std::string line = trimU8(pt.substr(pos, nl==std::string::npos ? std::string::npos : nl-pos));
            pos = (nl==std::string::npos) ? pt.size()+1 : nl+1;
            if (line.empty() || line[0]=='#') continue;
            if ((int)line.size() < qian + hou) { err = "match pattern too short: " + line; return false; }
            o.matchPatterns.push_back(line);
        }
        if (o.matchPatterns.empty()) { err = "match pattern file is empty"; return false; }
        o.matchQian = qian;
        o.matchHou = hou;
        o.matchFile = fp;
    } else {
        if (prefix.empty() && suffix.empty()) { err = "match.txt: need file= or prefix=/suffix="; return false; }
        o.matchQian = (int)prefix.size();
        o.matchHou = (int)suffix.size();
        if (o.matchQian + o.matchHou == 0 || o.matchQian + o.matchHou > 34) { err = "match.txt: prefix+suffix length invalid"; return false; }
        o.matchPatterns.push_back(prefix + suffix);
    }
    if (o.matchPatterns.size() > 255) { err = "too many match patterns"; return false; }
    return true;
}

static bool initGpu(Gpu& g, const Options& o, int devIndex) {
    auto devs = oclGetGPUDevices();
    if (devs.empty()) { fprintf(stderr,"no OpenCL GPU devices found\n"); return false; }
    if (devIndex < 0 || devIndex >= (int)devs.size()) { fprintf(stderr,"bad --device (have %zu)\n", devs.size()); return false; }
    g.dev = devs[devIndex];
    printf("GPU: %s | %s | %s | CUs=%u\n",
        oclInfoString(g.dev, CL_DEVICE_NAME).c_str(),
        oclInfoString(g.dev, CL_DEVICE_VENDOR).c_str(),
        oclInfoString(g.dev, CL_DEVICE_VERSION).c_str(),
        oclInfoUInt(g.dev, CL_DEVICE_MAX_COMPUTE_UNITS));

    cl_int err = 0;
    g.ctx = g_ocl.clCreateContext(nullptr,1,&g.dev,nullptr,nullptr,&err);
    check(err,"clCreateContext");
    g.queue = g_ocl.clCreateCommandQueue(g.ctx,g.dev,0,&err);
    check(err,"clCreateCommandQueue");

    std::string src = readKernelSource();
    const char* p = src.c_str();
    size_t len = src.size();
    g.program = g_ocl.clCreateProgramWithSource(g.ctx,1,&p,&len,&err);
    check(err,"clCreateProgramWithSource");
    char opts[256];
    snprintf(opts,sizeof(opts),"-D PROFANITY_INVERSE_SIZE=%d -D PROFANITY_MAX_SCORE=%d",
             o.inverseSize, 63);
    err = g_ocl.clBuildProgram(g.program,1,&g.dev,opts,nullptr,nullptr);
    if (err != CL_SUCCESS) {
        size_t n=0;
        g_ocl.clGetProgramBuildInfo(g.program,g.dev,CL_PROGRAM_BUILD_LOG,0,nullptr,&n);
        std::vector<char> log(n?n:1);
        g_ocl.clGetProgramBuildInfo(g.program,g.dev,CL_PROGRAM_BUILD_LOG,n,log.data(),&n);
        fprintf(stderr,"kernel build failed:\n%s\n", log.data());
        return false;
    }
    g.kInit  = g_ocl.clCreateKernel(g.program,"profanity_init",&err);   check(err,"profanity_init");
    g.kInv   = g_ocl.clCreateKernel(g.program,"profanity_inverse",&err);check(err,"profanity_inverse");
    g.kIter  = g_ocl.clCreateKernel(g.program,"profanity_iterate",&err);check(err,"profanity_iterate");
    const char* scoreName = o.combo ? "tron_score_combo"
                          : (o.mode=="lianhao") ? "tron_score_lianhao"
                          : (o.mode=="shunzi")  ? "tron_score_shunzi"
                          : "tron_score_match";
    g.kScore = g_ocl.clCreateKernel(g.program,scoreName,&err);          check(err,scoreName);

    g.size = (size_t)o.inverseSize * (size_t)o.inverseMultiple;
    if (g.size % (size_t)o.inverseSize != 0) { fprintf(stderr,"size error\n"); return false; }
    // precomp
    if (!tc::buildPrecomp((exeDir() + "\\precomp.bin").c_str())) { fprintf(stderr,"precomp build failed\n"); return false; }
    g.memPrecomp = g_ocl.clCreateBuffer(g.ctx, CL_MEM_READ_ONLY|CL_MEM_COPY_HOST_PTR,
        tc::PRECOMP_COUNT*sizeof(tc::PrecompPoint), tc::g_precomp.data(), &err); check(err,"precomp buffer");
    size_t bufBytes = g.size * 64;
    g.memDelta   = g_ocl.clCreateBuffer(g.ctx, CL_MEM_READ_WRITE, bufBytes, nullptr, &err); check(err,"delta buffer");
    g.memInverse = g_ocl.clCreateBuffer(g.ctx, CL_MEM_READ_WRITE, bufBytes, nullptr, &err); check(err,"inverse buffer");
    g.memLambda  = g_ocl.clCreateBuffer(g.ctx, CL_MEM_READ_WRITE, bufBytes, nullptr, &err); check(err,"lambda buffer");
    g.memResult  = g_ocl.clCreateBuffer(g.ctx, CL_MEM_READ_WRITE, sizeof(ResultEntry)*64*(size_t)o.batch, nullptr, &err); check(err,"result buffer");

    // seed
    uint8_t rnd[32];
    if (!tc::secureRandom32(rnd)) { fprintf(stderr,"BCryptGenRandom failed\n"); return false; }
    U256 raw; for (int i=0;i<4;i++){ raw.w[i]=0; for (int j=0;j<8;j++) raw.w[i] |= (uint64_t)rnd[i*8+j] << (j*8); }
    g.seedU = tc::reduceModN(raw);
    g.seed.x=g.seedU.w[0]; g.seed.y=g.seedU.w[1]; g.seed.z=g.seedU.w[2]; g.seed.w=g.seedU.w[3];
    printf("random 256-bit base key generated with Windows CSPRNG (not printed, not stored)\n");

    if (o.combo) {
        std::vector<uint8_t> pats;
        for (auto& s : o.matchPatterns) {
            for (int i=0;i<o.matchQian;i++) pats.push_back((uint8_t)s[i]);
            for (int i=0;i<o.matchHou;i++) pats.push_back((uint8_t)s[s.size()-o.matchHou+i]);
        }
        if (pats.empty()) {
            g.memPats = g_ocl.clCreateBuffer(g.ctx, CL_MEM_READ_ONLY, 1, nullptr, &err);
        } else {
            g.memPats = g_ocl.clCreateBuffer(g.ctx, CL_MEM_READ_ONLY|CL_MEM_COPY_HOST_PTR,
                pats.size(), pats.data(), &err);
        }
        check(err,"combo pattern buffer");
        cl_uchar lianhou = (cl_uchar)o.hou;
        cl_uchar seqhou  = (cl_uchar)o.alsoSeq;
        cl_uchar listNum = (cl_uchar)o.matchPatterns.size();
        cl_uchar mq = (cl_uchar)o.matchQian, mh = (cl_uchar)o.matchHou;
        cl_uchar ignoreCase = (cl_uchar)(o.matchIgnoreCase ? 1 : 0);
        cl_uchar liancihou = (cl_uchar)o.lianhaoIgnoreCaseHou;
        cl_uint rb0 = 0;
        check(g_ocl.clSetKernelArg(g.kScore,0,sizeof(cl_mem),&g.memInverse),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,1,sizeof(cl_mem),&g.memResult),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,2,sizeof(cl_uchar),&lianhou),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,3,sizeof(cl_uchar),&seqhou),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,4,sizeof(cl_mem),&g.memPats),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,5,sizeof(cl_uchar),&listNum),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,6,sizeof(cl_uchar),&mq),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,7,sizeof(cl_uchar),&mh),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,8,sizeof(cl_uchar),&ignoreCase),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,9,sizeof(cl_uchar),&liancihou),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,10,sizeof(cl_uint),&rb0),"arg");
    } else if (o.mode == "match") {
        g.matchMode = true;
        std::vector<uint8_t> pats;
        pats.reserve(o.patterns.size()*64);
        for (auto& s : o.patterns) {
            for (int i=0;i<o.qian;i++) pats.push_back((uint8_t)s[i]);
            for (int i=0;i<o.hou;i++) pats.push_back((uint8_t)s[s.size()-o.hou+i]);
        }
        g.memPats = g_ocl.clCreateBuffer(g.ctx, CL_MEM_READ_ONLY|CL_MEM_COPY_HOST_PTR,
            pats.size()?pats.size():1, pats.empty()?nullptr:pats.data(), &err); check(err,"pattern buffer");
        cl_uchar listNum = (cl_uchar)o.patterns.size(), qian=(cl_uchar)o.qian, hou=(cl_uchar)o.hou;
        cl_uint rb0=0;
        check(g_ocl.clSetKernelArg(g.kScore,0,sizeof(cl_mem),&g.memInverse),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,1,sizeof(cl_mem),&g.memResult),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,2,sizeof(cl_mem),&g.memPats),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,3,sizeof(cl_uchar),&listNum),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,4,sizeof(cl_uchar),&qian),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,5,sizeof(cl_uchar),&hou),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,6,sizeof(cl_uint),&rb0),"arg");
    } else if (o.mode == "lianhao") {
        cl_uchar hou = (cl_uchar)o.hou;
        cl_uchar liancihou = (cl_uchar)o.lianhaoIgnoreCaseHou;
        cl_uint rb0=0;
        check(g_ocl.clSetKernelArg(g.kScore,0,sizeof(cl_mem),&g.memInverse),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,1,sizeof(cl_mem),&g.memResult),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,2,sizeof(cl_uchar),&hou),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,3,sizeof(cl_uchar),&liancihou),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,4,sizeof(cl_uint),&rb0),"arg");
    } else {
        cl_uchar hou = (cl_uchar)o.hou;
        cl_uint rb0=0;
        check(g_ocl.clSetKernelArg(g.kScore,0,sizeof(cl_mem),&g.memInverse),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,1,sizeof(cl_mem),&g.memResult),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,2,sizeof(cl_uchar),&hou),"arg");
        check(g_ocl.clSetKernelArg(g.kScore,3,sizeof(cl_uint),&rb0),"arg");
    }

    // static kernel args
    check(g_ocl.clSetKernelArg(g.kInit,0,sizeof(cl_mem),&g.memPrecomp),"arg");
    check(g_ocl.clSetKernelArg(g.kInit,1,sizeof(cl_mem),&g.memDelta),"arg");
    check(g_ocl.clSetKernelArg(g.kInit,2,sizeof(cl_mem),&g.memLambda),"arg");
    check(g_ocl.clSetKernelArg(g.kInit,3,sizeof(cl_mem),&g.memResult),"arg");
    cl_ulong4 seed = g.seed;
    check(g_ocl.clSetKernelArg(g.kInit,4,sizeof(cl_ulong4),&seed),"arg");
    check(g_ocl.clSetKernelArg(g.kInv,0,sizeof(cl_mem),&g.memDelta),"arg");
    check(g_ocl.clSetKernelArg(g.kInv,1,sizeof(cl_mem),&g.memInverse),"arg");
    check(g_ocl.clSetKernelArg(g.kIter,0,sizeof(cl_mem),&g.memDelta),"arg");
    check(g_ocl.clSetKernelArg(g.kIter,1,sizeof(cl_mem),&g.memInverse),"arg");
    check(g_ocl.clSetKernelArg(g.kIter,2,sizeof(cl_mem),&g.memLambda),"arg");
    return true;
}

// ---- helpers for key accounting ----
static U256 keyFromSeed(const U256& seed, uint64_t round, uint64_t foundId) {
    // The kernel's point h_init is seed+id*2^192, then profanity_init adds G and the
    // first profanity_iterate hashes the point for seed+id*2^192+2G; each round adds G.
    // So the hashed scalar is seed + round + 2 + foundId*2^192.
    U256 k = seed;
    unsigned __int128 t = (unsigned __int128)k.w[0] + round + 2;
    k.w[0] = (uint64_t)t; uint64_t c = (uint64_t)(t>>64);
    for (int i=1;i<4;i++){ t = (unsigned __int128)k.w[i] + c; k.w[i]=(uint64_t)t; c=(uint64_t)(t>>64); }
    t = (unsigned __int128)k.w[3] + foundId;
    k.w[3] = (uint64_t)t; // overflow at bit 256 is astronomically unlikely; reduceModN later
    return tc::reduceModN(k);
}
static U256 addSmallSigned(U256 k, long long d) {
    if (d >= 0) {
        unsigned __int128 t = (unsigned __int128)k.w[0] + (uint64_t)d;
        k.w[0] = (uint64_t)t; uint64_t c = (uint64_t)(t >> 64);
        for (int i=1;i<4 && c;i++){ t = (unsigned __int128)k.w[i] + c; k.w[i]=(uint64_t)t; c=(uint64_t)(t>>64); }
    } else {
        uint64_t borrow = (uint64_t)(-d);
        unsigned __int128 t = (unsigned __int128)k.w[0] - borrow;
        k.w[0] = (uint64_t)t; uint64_t b = (uint64_t)((t >> 64) & 1);
        for (int i=1;i<4 && b;i++){ t = (unsigned __int128)k.w[i] - 1; k.w[i]=(uint64_t)t; b=(uint64_t)((t>>64)&1); }
    }
    return k;
}
static bool hostPatternCheck(const Options& o, const std::string& addr) {
    const char* B58 = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
    auto idx = [&](char c)->int { const char* p = strchr(B58,c); return p? (int)(p-B58):-1; };
    if (o.mode=="lianhao") {
        if (trailSameCount(addr) >= o.hou) return true;
        if (o.lianhaoIgnoreCaseHou > 0) {
            int ci = trailSameCountCI(addr);
            if (ci >= o.lianhaoIgnoreCaseHou && hasMixedCaseRun(addr, ci)) return true;
        }
        // combined mode: accept N-digit ascending Base58 sequence as well
        int last = idx(addr[33]);
        if (last < 0) return false;
        int s = 1;
        for (int i=1;i<34;i++){ if (idx(addr[33-i]) == last-i) s++; else break; }
        return s>=o.hou;
    }
    if (o.mode=="shunzi") {
        int last = idx(addr[33]);
        if (last < o.hou-1) return false;
        for (int i=1;i<o.hou;i++) if (idx(addr[33-i]) != last-i) return false;
        return true;
    }
    for (auto& p : o.patterns) {
        bool ok = true;
        for (int i=0;i<o.qian;i++){ if (p[i]!='?' && p[i]!=addr[i]) { ok=false; break; } }
        if (ok) for (int i=0;i<o.hou;i++){ char c=p[p.size()-o.hou+i]; if (c!='?' && c!=addr[33-o.hou+1+i]) { ok=false; break; } }
        if (ok) return true;
    }
    return false;
}

int main(int argc, char** argv) {
    SetConsoleCtrlHandler(ctrlHandler, TRUE);
    Options o;
    std::string configPath;
    if (argc == 1) {
        std::string def = exeDir() + "\\tron-vanity.ini";
        if (fileExistsU8(def)) configPath = def;
        else { usage(argv[0]); return 1; }
    } else {
        if (!parseArgs(argc, argv, o)) { usage(argv[0]); return 1; }
        if (!o.configPath.empty()) configPath = resolvePath(o.configPath);
    }
    if (!configPath.empty()) {
        std::string err;
        if (!loadMainConfig(configPath, o, err)) { fprintf(stderr, "config error: %s\n", err.c_str()); return 1; }
        std::string mcfg = exeDir() + "\\match.txt";
        if (fileExistsU8(mcfg)) {
            if (!loadMatchConfig(mcfg, o, err)) { fprintf(stderr, "match config error: %s\n", err.c_str()); return 1; }
        }
        if (o.hou <= 0 && o.alsoSeq <= 0 && o.matchPatterns.empty() && o.lianhaoIgnoreCaseHou <= 0) {
            fprintf(stderr, "config: no enabled target (set lianhao_hou / lianhao_ignore_case_hou / shunzi_hou, or create match.txt)\n");
            return 1;
        }
        o.combo = true;
        o.mode = "lianhao";
    }
    if (!oclLoad()) { fprintf(stderr,"OpenCL load failed: %s\n", g_ocl.err.c_str()); return 1; }
    if (o.listOnly || o.device < 0) {
        auto devs = oclGetGPUDevices();
        for (size_t i=0;i<devs.size();i++) printf("[%zu] %s | %s | %s\n", i,
            oclInfoString(devs[i],CL_DEVICE_NAME).c_str(),
            oclInfoString(devs[i],CL_DEVICE_VENDOR).c_str(),
            oclInfoString(devs[i],CL_DEVICE_VERSION).c_str());
        return 0;
    }
    std::string outDir = exeDir();
    std::string precompPath = outDir + "\\precomp.bin";
    std::string singleOut = o.outputExplicit ? resolvePath(o.output) : "";
    printf("tron-vanity - clean TRON vanity generator (no network code)\n");
    printU(("结果目录: " + outDir + "\n").c_str());
    if (o.outputExplicit) printU(("结果文件: " + singleOut + "\n").c_str());
    printU("保存规则: 连号按实际位数分类，如 6A数字地址.txt / 7A字母地址.txt；连号忽略大小写时混合大小写另存 NA不区分大小写字母地址.txt；顺子按实际位数（N位顺子地址.txt）；高仿为 高仿地址.txt；自定义为 自定义地址.txt；同一密钥可同时写入多个分类文件\n");
    if (o.combo) {
        printfU("mode=combo lianhao_hou=%d shunzi_hou=%d match_patterns=%zu", o.hou, o.alsoSeq, o.matchPatterns.size());
        if (o.lianhaoIgnoreCaseHou > 0) printfU(" lianhao_ignore_case_hou=%d", o.lianhaoIgnoreCaseHou);
        if (!o.matchFile.empty()) printfU(" match_file=%s", o.matchFile.c_str());
        if (o.matchIgnoreCase) printfU(" ignore_case=1");
    } else {
        printfU("mode=%s", o.mode.c_str());
        if (o.mode=="lianhao"||o.mode=="shunzi") printfU(" hou=%d", o.hou);
        if (o.mode=="lianhao" && o.lianhaoIgnoreCaseHou > 0) printfU(" lianhao_ignore_case_hou=%d", o.lianhaoIgnoreCaseHou);
        else printfU(" qian=%d hou=%d patterns=%zu", o.qian, o.hou, o.patterns.size());
    }
    printfU(" size=%d device=%d\n", o.inverseSize*o.inverseMultiple, o.device);

    Gpu g;
    if (!initGpu(g,o,o.device)) return 1;

    const size_t globalSize = g.size;
    size_t local = (size_t)o.localWork;
    cl_int err = 0;
    // initialize all points
    {
        size_t gs = globalSize, ls = local;
        const size_t* pls = ls? &ls : nullptr;
        err = g_ocl.clEnqueueNDRangeKernel(g.queue,g.kInit,1,nullptr,&gs,pls,0,nullptr,nullptr);
        check(err,"init kernel");
        check(g_ocl.clFinish(g.queue),"finish init");
    }
    printf("initialized %zu points, starting search...\n", globalSize);
    outStart();
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED); // keep system awake while searching
    std::string runStart = nowString();
    std::string statusPath = outDir + "\\运行状态.txt";
    std::string modeDesc;
    if (o.combo) modeDesc = "combo lianhao=" + std::to_string(o.hou) + (o.lianhaoIgnoreCaseHou > 0 ? " lianhao_ci=" + std::to_string(o.lianhaoIgnoreCaseHou) : std::string("")) + " shunzi=" + std::to_string(o.alsoSeq) + " match=" + std::to_string(o.matchPatterns.size());
    else { modeDesc = o.mode; if (o.mode=="lianhao" || o.mode=="shunzi") modeDesc += " hou=" + std::to_string(o.hou); if (o.mode=="lianhao" && o.lianhaoIgnoreCaseHou > 0) modeDesc += " lianhao_ci=" + std::to_string(o.lianhaoIgnoreCaseHou); }
    auto tStatus = std::chrono::steady_clock::now();
    writeUtf8FileOverwrite(statusPath, "status=starting\nmode=" + modeDesc + "\nstart=" + runStart + "\n");

    FILE* out = nullptr;
    if (o.outputExplicit) {
        out = fopen(singleOut.c_str(), "ab");
        if (!out) {
            printU(("无法写入结果文件: " + singleOut + "\n").c_str());
            printfU("按回车键退出...");
            fflush(stdout);
            getchar();
            return 1;
        }
    }

    auto tStart = std::chrono::steady_clock::now();
    auto tLast = tStart;
    unsigned long long lastKeys = 0, totalKeys = 0;
    long long totalHits = 0;
    int keyOffset = 0; bool offsetKnown = false; (void)keyOffset;

        const int BATCH = o.batch;
    const size_t RESULT_STRIDE = 64;
    std::vector<ResultEntry> results(RESULT_STRIDE * (size_t)BATCH);
    while (!g_stop) {
        const size_t resultElems = RESULT_STRIDE * (size_t)BATCH;
        memset(results.data(), 0, sizeof(ResultEntry) * resultElems);
        check(g_ocl.clEnqueueWriteBuffer(g.queue, g.memResult, 1, 0, sizeof(ResultEntry)*resultElems, results.data(), 0, nullptr, nullptr), "write result");
        size_t invGlobal = g.size / (size_t)o.inverseSize;
        size_t ls = local;
        if (ls && (globalSize % ls != 0 || invGlobal % ls != 0)) ls = 0;
        const size_t* pls = ls ? &ls : nullptr;
        for (int rr = 0; rr < BATCH; ++rr) {
            cl_uint rb = (cl_uint)(rr * (int)RESULT_STRIDE);
            int rbIndex = o.combo ? 10 : ((o.mode=="match") ? 6 : ((o.mode=="lianhao") ? 4 : 3));
            check(g_ocl.clSetKernelArg(g.kScore, rbIndex, sizeof(cl_uint), &rb), "arg resultBase");
            size_t gs = invGlobal;
            err = g_ocl.clEnqueueNDRangeKernel(g.queue, g.kInv, 1, nullptr, &gs, pls, 0, nullptr, nullptr);
            check(err,"inverse kernel");
            gs = globalSize;
            err = g_ocl.clEnqueueNDRangeKernel(g.queue, g.kIter, 1, nullptr, &gs, pls, 0, nullptr, nullptr);
            check(err,"iterate kernel");
            err = g_ocl.clEnqueueNDRangeKernel(g.queue, g.kScore, 1, nullptr, &gs, pls, 0, nullptr, nullptr);
            check(err,"score kernel");
        }
        check(g_ocl.clFinish(g.queue),"finish batch");
        check(g_ocl.clEnqueueReadBuffer(g.queue, g.memResult, 1, 0, sizeof(ResultEntry)*resultElems, results.data(), 0, nullptr, nullptr), "read result");
        for (int rr = 0; rr < BATCH; ++rr) {
            const ResultEntry* base = &results[(size_t)rr * RESULT_STRIDE];
            uint32_t foundCount = base[0].found;
            if (foundCount > 63) foundCount = 63;
            uint64_t thisRound = g.round + (uint64_t)rr;
            for (uint32_t i = 0; i < foundCount; ++i) {
                const ResultEntry& r = base[1 + i];
                U256 key = keyFromSeed(g.seedU, thisRound, r.foundId);
                std::string addr;
                bool ok = false;
                for (int d = -2; d <= 2 && !ok; d++) {
                    U256 kk = addSmallSigned(key, d);
                    std::string aa;
                    if (tc::verifyKey(kk, r.hash, aa)) {
                        ok = true; addr = aa; key = kk;
                        if (!offsetKnown) { offsetKnown = true; keyOffset = d; if (d) { char b[128]; snprintf(b, sizeof(b), "\n[notice] key accounting offset = %+d (adjusted automatically)\n", d); outMsg(b); } }
                    }
                }
                if (!ok) {
                    char b[160]; snprintf(b, sizeof(b), "\n[warn] found candidate but CPU verification failed (id=%u). skipped.\n", r.foundId); outMsg(b);
                    continue;
                }
                std::vector<std::string> targetFiles;
                if (o.combo) {
                    int sameExact = trailSameCount(addr);
                    int sameCI = trailSameCountCI(addr);
                    int seq  = trailSeqCount(addr);
                    bool m = false;
                    auto fold = [](char c)->char { return (c>='A' && c<='Z') ? (char)(c+32) : c; };
                    for (auto& pp : o.matchPatterns) {
                        bool ok = true;
                        for (int i=0;i<o.matchQian;i++){
                            char c=pp[i];
                            if (c!='?' && (o.matchIgnoreCase ? fold(c)!=fold(addr[i]) : c!=addr[i])) { ok=false; break; }
                        }
                        if (ok) for (int i=0;i<o.matchHou;i++){
                            char c=pp[pp.size()-o.matchHou+i];
                            char a=addr[33-o.matchHou+1+i];
                            if (c!='?' && (o.matchIgnoreCase ? fold(c)!=fold(a) : c!=a)) { ok=false; break; }
                        }
                        if (ok) { m = true; break; }
                    }
                    bool isLianExact = (o.hou>0 && sameExact>=o.hou);
                    bool isLianCI = (o.lianhaoIgnoreCaseHou>0 && sameCI>=o.lianhaoIgnoreCaseHou && hasMixedCaseRun(addr, sameCI));
                    bool isLian = isLianExact || isLianCI;
                    bool isSeq  = (o.alsoSeq>0 && seq>=o.alsoSeq);
                    if (!(isLian || isSeq || m)) { outMsg("\n[warn] kernel hit does not match any target, skipped: " + addr + "\n"); continue; }
                    if (isLianExact) targetFiles.push_back(lianCategoryName(sameExact, addr));
                    if (isLianCI) targetFiles.push_back(std::to_string(sameCI) + "A不区分大小写字母地址.txt");
                    if (isSeq) targetFiles.push_back(std::to_string(seq)+"位顺子地址.txt");
                    if (m) targetFiles.push_back(o.matchFile.empty() ? "自定义地址.txt" : "高仿地址.txt");
                } else {
                    if (!hostPatternCheck(o, addr)) { outMsg("\n[warn] kernel hit does not match host pattern check, skipped: " + addr + "\n"); continue; }
                    targetFiles.push_back(categorizeFile(o, addr));
                }
                totalHits++;
                std::string keyHex = tc::toHex(key,64);
                std::string genTime = nowString();
                outMsg("\nHIT #" + std::to_string(totalHits) + "\n  时间:    " + genTime +
                       "\n  Key:     " + keyHex + "\n  Address: " + addr + "\n");
                std::string line = "Key: " + keyHex + "  Address: " + addr + "  生成时间: " + genTime + "\n";
                if (out) {
                    fwrite(line.data(), 1, line.size(), out);
                    fflush(out);
                } else {
                    for (auto& fn : targetFiles) {
                        std::string fpath = outDir + "\\" + fn;
                        if (!appendUtf8File(fpath, line)) {
                            const char* tmpDir = getenv("TEMP");
                            std::string fb = std::string(tmpDir ? tmpDir : ".") + "\\tron-vanity_found.txt";
                            if (appendUtf8File(fb, line)) outMsg("无法写入结果文件: " + fpath + "\n已自动改存到: " + fb + "\n");
                            else outMsg("无法写入结果文件: " + fpath + "（临时目录也写入失败，本条只显示在控制台）\n");
                        }
                    }
                }
                if (o.maxHits > 0 && totalHits >= o.maxHits) { g_stop = true; break; }
            }
            if (g_stop) break;
        }
        g.round += (uint64_t)BATCH;
        totalKeys += (unsigned long long)g.size * (unsigned long long)BATCH;
        auto now = std::chrono::steady_clock::now();
        double dt = std::chrono::duration<double>(now-tLast).count();
        if (dt >= 1.0) {
            double total = std::chrono::duration<double>(now-tStart).count();
            double speed = (double)(totalKeys - lastKeys) / dt;
            double avg = (double)totalKeys / total;
            char pbuf[256];
            snprintf(pbuf, sizeof(pbuf), "\rround=%llu  %.2f MH/s (avg %.2f)  hits=%lld   ",
                     (unsigned long long)g.round, speed/1e6, avg/1e6, totalHits);
            outProgress(pbuf);
            tLast = now;
            lastKeys = totalKeys;
            if (std::chrono::duration<double>(now-tStatus).count() >= 5.0) {
                char sbuf[512];
                snprintf(sbuf, sizeof(sbuf),
                         "status=running\nmode=%s\nstart=%s\nnow=%s\nround=%llu\nspeed=%.2f MH/s (avg %.2f)\nhits=%lld\n",
                         modeDesc.c_str(), runStart.c_str(), nowString().c_str(),
                         (unsigned long long)g.round, speed/1e6, avg/1e6, totalHits);
                writeUtf8FileOverwrite(statusPath, sbuf);
                tStatus = now;
            }
        }
    }
    if (out) fclose(out);
    SetThreadExecutionState(ES_CONTINUOUS);
    {
        char sbuf[512];
        snprintf(sbuf, sizeof(sbuf), "status=stopped\nmode=%s\nstart=%s\nnow=%s\nround=%llu\nhits=%lld\n",
                 modeDesc.c_str(), runStart.c_str(), nowString().c_str(),
                 (unsigned long long)g.round, totalHits);
        writeUtf8FileOverwrite(statusPath, sbuf);
    }
    outMsg("\nstopped. round=" + std::to_string((unsigned long long)g.round) + " hits=" + std::to_string(totalHits) + "\n");
    if (o.outputExplicit) outMsg("结果文件: " + singleOut + "\n");
    else outMsg("结果目录: " + outDir + "\n");
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    outStop();
    return 0;
}
