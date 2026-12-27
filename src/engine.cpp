#include "engine.h"
#include "core.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <ks.h>
#include <ksproxy.h>
#include <ksmedia.h>
#include <cfgmgr32.h>
#include <wrl/client.h>
#include <math.h>
#include <stdio.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <thread>
#include <ppl.h>
using Microsoft::WRL::ComPtr; namespace fs = std::filesystem;
struct Fail { HRESULT h; const char* what; };
#define CK(x) do { HRESULT h_ = (x); if (FAILED(h_)) throw Fail{h_, #x}; } while (0)
static const int W = 1920, H = 1080, RAWSZ = 2592000;
struct Par { float K = 1.45f, Rd = 2.59f, Ratio = 1, Nmax = 24, Lo = 5.5f, Hi = 10, Spat = 1, Step = 1, WbR = 1.78f, WbB = 1.51f, Gain = 8, View = 0, First = 1, Level = 0, Black = 64, Grain = .2f, ColS = 1, Calm = 1.5f, Speck = .6f, Contrast = .25f, Sat = 1, Sharp = 0, Flip = 0, Raw = 0; };

#include "gpu.inc"
#include "log.h"
#include "stats.inc"
#include "cpu.inc"

static std::string shaderText() { HRSRC r = FindResourceW(nullptr, L"SHADERS", RT_RCDATA); return r ? std::string((const char*)LockResource(LoadResource(nullptr, r)), SizeofResource(nullptr, r)) : std::string(); }
// settings -> shader numbers
template <class G> static void apply(G& g, const Settings& s) {
    Par& p = g.p; int d = s.denoiser; p.Nmax = d == DN_SMOOTH ? 1 : s.frames; p.Lo = 5.5f / s.motion; p.Hi = 10 / s.motion; g.spatial = d != DN_AVERAGE; p.Spat = s.detail; p.ColS = s.colour; p.Calm = s.fade; p.Speck = s.speck; p.Grain = s.grain; p.Contrast = s.contrast; p.Sat = s.sat; p.Sharp = s.sharp; p.Flip = (float)s.flip;
}
static void measure(const Picture& o, Info& i) {
    memset(i.hist, 0, sizeof i.hist); double sum = 0; int n = 0, lo = 0, hi = 0; for (UINT32 y = 4; y < o.h; y += 8) for (UINT32 x = 4; x < o.w; x += 8) { int v = std::clamp((o.nv12[(size_t)y * o.w + x] - 16) * 255 / 219, 0, 255); i.hist[v >> 2]++; sum += v; n++; lo += v < 3; hi += v > 252; } i.mean = (float)(sum / n / 255); i.dark = (float)lo / n; i.blown = (float)hi / n;
}
static void scale(const std::vector<BYTE>& s, Picture& o, UINT32 w, UINT32 h, bool flip) {   // Surface's own picture to the size the app asked for
    o.w = w; o.h = h; o.nv12.resize((size_t)w * h * 3 / 2); if (w == W && h == H && !flip) { o.nv12 = s; return; }
    for (UINT32 y = 0; y < h; y++) for (UINT32 x = 0; x < w; x++) o.nv12[(size_t)y * w + x] = s[(size_t)(y * H / h) * W + (flip ? w - 1 - x : x) * W / w];
    for (UINT32 y = 0; y < h / 2; y++) for (UINT32 x = 0; x < w / 2; x++) { const BYTE* q = &s[(size_t)W * H + (size_t)(y * H / h) * W + (size_t)((flip ? w / 2 - 1 - x : x) * W / w) * 2]; BYTE* t = &o.nv12[(size_t)w * h + (size_t)y * w + (size_t)x * 2]; t[0] = q[0]; t[1] = q[1]; }
}

static const GUID CTL = {0x5750b0df,0x5d77,0x4fc3,{0x86,0xea,0xcb,0x91,0x2c,0xf8,0xc8,0x16}}, RAWB = {0x2f7c35ca,0x4d4c,0x4a28,{0xb5,0xcf,0xec,0xf8,0x8a,0x6d,0x54,0x5d}}, META = {0x2EBE23A8,0xFAF5,0x444A,{0xA6,0xA2,0xEB,0x81,0x08,0x80,0xAB,0x5D}}, GRP = {0x669c7214,0x0a88,0x4311,{0xa7,0xf3,0x4e,0x79,0x82,0x0e,0x33,0xbd}};
static double now() { LARGE_INTEGER a, b; QueryPerformanceCounter(&a); QueryPerformanceFrequency(&b); return double(a.QuadPart) / b.QuadPart; }
static std::wstring findGroup() {   // the camera group that contains the Qualcomm camera
    ULONG n = 0; GUID g = GRP; CM_Get_Device_Interface_List_SizeW(&n, &g, nullptr, CM_GET_DEVICE_INTERFACE_LIST_PRESENT); std::vector<wchar_t> b(n + 1); CM_Get_Device_Interface_ListW(&g, nullptr, b.data(), n, CM_GET_DEVICE_INTERFACE_LIST_PRESENT); std::wstring maybe;
    for (wchar_t* s = b.data(); *s; s += wcslen(s) + 1) {
        if (!wcsstr(s, L"SGDEVAPI")) continue; ComPtr<IMFSensorGroup> sg; DWORD c = 0; bool readable = false; if (SUCCEEDED(MFCreateSensorGroup(s, &sg)) && SUCCEEDED(sg->GetSensorDeviceCount(&c)))
            for (DWORD i = 0; i < c; i++) { ComPtr<IMFSensorDevice> d; wchar_t t[512]{}; LONG w = 0; if (SUCCEEDED(sg->GetSensorDevice(i, &d)) && SUCCEEDED(d->GetSymbolicLink(t, 512, &w))) { readable = true; _wcsupr_s(t); if (wcsstr(t, L"QCOM_AVSTREAM")) return s; } }
        if (!readable && maybe.empty()) maybe = s; }
    return maybe;
}
void (*EngineStuck)(const wchar_t*) = nullptr; static std::atomic<bool> g_hidden;
// If raw frames have never arrived since the app started, use the normal picture rather than no picture.
static std::atomic<bool> g_rawSeen, g_rawAsked, g_noRaw; static std::atomic<int> g_without; static int g_rawFails;
void EngineCameraHidden(bool h) { g_hidden = h; }
// A time limit on calls into the camera driver, which can simply never return. Costs nothing while all is well.
struct Limit {
    const wchar_t* what; PTP_TIMER t; static void CALLBACK hit(PTP_CALLBACK_INSTANCE, void* c, PTP_TIMER) { if (EngineStuck) EngineStuck(((Limit*)c)->what); }
    Limit(const wchar_t* w, int ms) : what(w) { t = CreateThreadpoolTimer(hit, this, nullptr); LARGE_INTEGER d; d.QuadPart = -10000LL * ms; FILETIME f{d.LowPart, (DWORD)d.HighPart}; if (t) SetThreadpoolTimer(t, &f, 0, 0); }
    ~Limit() { if (t) { SetThreadpoolTimer(t, nullptr, 0, 0); WaitForThreadpoolTimerCallbacks(t, TRUE); CloseThreadpoolTimer(t); } }
};
struct Cam {
    ComPtr<IMFMediaSource> src; ComPtr<IMFSourceReader> r; ComPtr<IKsControl> ks; std::thread th; std::mutex m; std::condition_variable cv; std::vector<BYTE> raw, nv; double t = 0; bool fresh = false, isRaw = false; std::atomic<bool> stop{false}; std::atomic<HRESULT> err{S_OK};
    void ctl(ULONG a, ULONG b, ULONG c) { KSPROPERTY p{}; p.Set = CTL; p.Id = 6; p.Flags = KSPROPERTY_TYPE_SET; ULONG d[3] = {a, b, c}, n = 0; CK(ks->KsProperty(&p, sizeof p, d, sizeof d, &n)); }
    void open(bool wantRaw) { g_rawAsked = false;
        Limit lim(L"start", 15000);
        auto l = findGroup(); if (l.empty()) throw Fail{E_FAIL, "camera group"}; ComPtr<IMFAttributes> a; CK(MFCreateAttributes(&a, 2)); a->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID); a->SetString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, l.c_str()); CK(MFCreateDeviceSource(a.Get(), &src));
        isRaw = wantRaw && !g_noRaw && PluginIsPatched(ActivePlugin()); g_rawAsked = isRaw;   // the stock plug-in crashes on this control, so check its real bytes every time
        if (isRaw) { CK(src.As(&ks)); ctl(1, 0, 0); ctl(2, 0, 1); }
        CK(MFCreateSourceReaderFromMediaSource(src.Get(), nullptr, &r)); CK(r->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE)); bool ok = false;
        for (DWORD i = 0; !ok; i++) { ComPtr<IMFMediaType> t; if (FAILED(r->GetNativeMediaType(0, i, &t))) break; UINT32 w = 0, h = 0, n = 0, d = 1; MFGetAttributeSize(t.Get(), MF_MT_FRAME_SIZE, &w, &h); MFGetAttributeRatio(t.Get(), MF_MT_FRAME_RATE, &n, &d); if (w == W && h == H && d && n / d >= 29) { CK(r->SetCurrentMediaType(0, nullptr, t.Get())); ok = true; } }
        if (!ok) throw Fail{E_FAIL, "1080p stream"}; CK(r->SetStreamSelection(0, TRUE)); th = std::thread([this] { pump(); });
    }
    void pump() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED); std::vector<BYTE> a(RAWSZ), b(W * H * 3 / 2);
#ifdef TEST_STALL
        int seen_ = 0;
#endif
        while (!stop) {
#ifdef TEST_STALL   // tests only: behave like a driver that stops answering
            if (++seen_ > 30 && !wcsstr(GetCommandLineW(), L"/restart")) Sleep(INFINITE);
#endif
            DWORD i, f; LONGLONG ts; ComPtr<IMFSample> s; HRESULT h = r->ReadSample(0, 0, &i, &f, &ts, &s); if (FAILED(h) || (f & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_ENDOFSTREAM))) { err = FAILED(h) ? h : E_FAIL; cv.notify_all(); break; } if (!s) continue;
            if (isRaw) {
                ComPtr<IMFAttributes> q; UINT32 n = 0; bool got = SUCCEEDED(s->GetUnknown(META, IID_PPV_ARGS(&q))) && SUCCEEDED(q->GetBlobSize(RAWB, &n)) && n == (UINT32)RAWSZ && SUCCEEDED(q->GetBlob(RAWB, a.data(), n, &n));
#ifdef TEST_NORAW   // tests only: a laptop that never hands out raw frames
                got = false;
#endif
                if (!got) { if (++g_without > 45 && !g_rawSeen) { Log(L"no raw in the frames, last size %u", n); err = E_NOTIMPL; cv.notify_all(); break; } continue; } g_rawSeen = true;
            }
            ComPtr<IMFMediaBuffer> mb; if (FAILED(s->ConvertToContiguousBuffer(&mb))) continue; ComPtr<IMF2DBuffer> d2; if (SUCCEEDED(mb.As(&d2))) d2->ContiguousCopyTo(b.data(), (DWORD)b.size()); else { BYTE* p; DWORD l; if (SUCCEEDED(mb->Lock(&p, nullptr, &l))) { memcpy(b.data(), p, std::min((size_t)l, b.size())); mb->Unlock(); } }
            { std::lock_guard<std::mutex> g(m); raw.swap(a); nv.swap(b); a.resize(RAWSZ); b.resize(W * H * 3 / 2); t = now(); fresh = true; } cv.notify_all();
        }
        CoUninitialize();
    }
    bool get(std::vector<BYTE>& a, std::vector<BYTE>& b, double& when) { std::unique_lock<std::mutex> l(m); cv.wait_for(l, std::chrono::milliseconds(200), [&] { return fresh || FAILED(err.load()); }); if (!fresh) return false; raw.swap(a); nv.swap(b); raw.resize(RAWSZ); nv.resize(W * H * 3 / 2); fresh = false; when = t; return true; }
    ~Cam() {   // the reader waits for one more frame. If the stream has stalled that frame never comes, and the light would stay on
        Limit lim(L"stop", 5000); stop = true; if (th.joinable()) { if (WaitForSingleObject(th.native_handle(), 1000) == WAIT_TIMEOUT && src) { Log(L"camera stalled while stopping, forcing it"); std::thread([s = src] { s->Shutdown(); }).detach(); } th.join(); }
        r.Reset(); ks.Reset(); if (src) src->Shutdown();
    }
};

#include "shared.h"
static std::mutex g_m; static std::condition_variable g_cv; static Settings g_set; static bool g_quit, g_preview, g_viewer, g_fresh; static int g_cmp; static UINT32 g_vw, g_vh; static Picture g_main, g_cmpPic; static Info g_info; static HWND g_wnd; static UINT g_msg; static std::thread g_th;
struct Sender {   // hands finished pictures to the virtual camera
    HANDLE map = nullptr, ev = nullptr; Sl8Frames* f = nullptr; ULONGLONG tried = 0;
    void put(const Picture& p) { if (!f) { if (GetTickCount64() - tried < 100) return; tried = GetTickCount64(); map = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, SL8_MAP); if (map) f = (Sl8Frames*)MapViewOfFile(map, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(Sl8Frames)); ev = OpenEventW(EVENT_MODIFY_STATE, FALSE, SL8_EVENT); if (!f || !ev) { drop(); return; } }
        if (p.nv12.size() > SL8_SLOT) return; LONG s = (std::max((LONG)f->latest, 0L) + 1) % SL8_SLOTS; memcpy(f->nv12[s], p.nv12.data(), p.nv12.size()); f->w[s] = p.w; f->h[s] = p.h; MemoryBarrier(); f->latest = s; InterlockedIncrement64(&f->count); SetEvent(ev); }
    void drop() { if (f) UnmapViewOfFile(f); f = nullptr; if (map) CloseHandle(map); map = nullptr; if (ev) CloseHandle(ev); ev = nullptr; }
};
static bool busy(const Fail& f) { return f.h == (HRESULT)0xC00D3704 || f.h == HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION) || f.h == (HRESULT)0xC00D3EA3; }
static std::wstring explain(const Fail& f) {
    if (busy(f)) return L"Another app is using the camera. Waiting for it to finish."; if (f.h == E_ACCESSDENIED) return L"Camera access is turned off in Windows Settings, under Privacy.";
    wchar_t b[200]; swprintf_s(b, L"The camera did not start (%S, %08lx). Trying again.", f.what, f.h); return b;
}
template <class G> static void session(Sender& tx, G& g, const int cpu) {
    Settings s; Cam cam; cam.open(true); Log(L"camera on, raw %d", cam.isRaw); Stats st; std::vector<BYTE> raw, nv; int n = 0, fr = 0; double t0 = now(), lastSeen = t0, work = 0, lag = 0; float baseR = g.p.WbR, baseB = g.p.WbB; Info inf; inf.running = true; inf.haveRaw = cam.isRaw; int was = -1;
    for (;;) {
        bool pv, vw; int cmp; UINT32 w, h; { std::lock_guard<std::mutex> l(g_m); if (g_quit || !(g_preview || g_viewer)) return; s = g_set; pv = g_preview; vw = g_viewer; cmp = g_cmp; w = g_viewer ? g_vw : W; h = g_viewer ? g_vh : H; } if (s.cpu != cpu) return; double when;
        if (!cam.get(raw, nv, when)) { if (FAILED(cam.err.load())) throw Fail{cam.err.load(), "stream"}; if (now() - lastSeen > 6) throw Fail{E_FAIL, "no pictures"}; continue; }
        lastSeen = now(); double a = now(); Picture o, c; int d = cam.isRaw ? s.denoiser : DN_SURFACE; apply(g, s); if (d != was) { g.p.First = 1; was = d; }
        if (cam.isRaw && (d != DN_SURFACE || cmp == CMP_RAW)) {
            st.step(raw.data(), g.p, 64); g.p.WbR = baseR; g.p.WbB = baseB; if (s.autoWb) st.wb(g.p, nv.data(), W, n < 12); baseR = g.p.WbR; baseB = g.p.WbB; st.see(nv.data(), W); st.tone(g.p, s.bright, s.boost, n < 45); g.p.WbR *= powf(1.6f, s.warm * .6f + s.tint * .3f); g.p.WbB *= powf(1.6f, -s.warm * .6f + s.tint * .3f); g.frame(raw.data());
        }
        if (d == DN_SURFACE) scale(nv, o, w, h, s.flip != 0); else g.render(d == DN_OFF, o, w, h); if (vw) tx.put(o); else tx.drop();
        if (pv && cmp == CMP_RAW && cam.isRaw) g.render(true, c, w, h); if (pv && cmp == CMP_SURFACE) scale(nv, c, w, h, s.flip != 0);
        double e = now(); work += e - a; lag += e - when; n++; fr++; measure(o, inf); inf.gain = g.p.Gain; inf.light = st.light; inf.noise = sqrtf(st.R2);
        if (e - t0 >= .5) { inf.fps = (float)(fr / (e - t0)); inf.load = (float)(work / (e - t0)); inf.delay = (float)(1000 * lag / fr); t0 = e; fr = 0; work = lag = 0; }
        if (pv) { { std::lock_guard<std::mutex> l(g_m); std::swap(g_main, o); std::swap(g_cmpPic, c); g_info = inf; g_fresh = true; } PostMessageW(g_wnd, g_msg, 0, 0); }
    }
}
static void loop() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED); MFStartup(MF_VERSION); Sender tx;
    for (;;) {
        { std::unique_lock<std::mutex> l(g_m); g_cv.wait(l, [] { return g_quit || g_preview || g_viewer; }); if (g_quit) break; } std::wstring err; try { bool cpu; { std::lock_guard<std::mutex> l(g_m); cpu = g_set.cpu != 0; } if (cpu) { auto g = std::make_unique<Cpu>(); session(tx, *g, 1); } else { Gpu g; g.init(shaderText(), false); session(tx, g, 0); } } catch (const Fail& f) { err = explain(f); Log(L"camera fault: %S %08lx", f.what, f.h); if (g_rawAsked.exchange(false) && !g_rawSeen && !busy(f) && f.h != E_ACCESSDENIED && (f.h == E_NOTIMPL || ++g_rawFails == 2)) { g_noRaw = true; Log(L"raw never arrived, using the normal picture"); } }
        bool idle; { std::unique_lock<std::mutex> l(g_m); idle = !(g_preview || g_viewer); g_info.running = false; g_info.error = err; g_fresh = true; } PostMessageW(g_wnd, g_msg, 0, 0); if (idle) tx.drop(); if (err.empty()) Log(L"camera off");
        // nobody is watching, so the sensor must lose power. If it has not after nine seconds, something is stuck
        if (idle && g_hidden) { bool on = true; for (int i = 0; i < 3 && on; i++) { std::unique_lock<std::mutex> l(g_m); if (g_cv.wait_for(l, std::chrono::seconds(3), [] { return g_quit || g_preview || g_viewer; })) on = false; else { l.unlock(); on = g_hidden && SensorPowered(); } } if (on && EngineStuck) EngineStuck(L"light still on"); }
        if (!err.empty()) { std::unique_lock<std::mutex> l(g_m); g_cv.wait_for(l, std::chrono::seconds(2), [] { return g_quit; }); }
    }
    tx.drop(); MFShutdown(); CoUninitialize();
}
void EngineStart(HWND w, UINT m) { g_wnd = w; g_msg = m; g_th = std::thread(loop); }
void EngineStop() { { std::lock_guard<std::mutex> l(g_m); g_quit = true; } g_cv.notify_all(); if (g_th.joinable()) g_th.join(); }
void EngineSettings(const Settings& s) { std::lock_guard<std::mutex> l(g_m); g_set = s; }
void EnginePreview(bool on, int c) { { std::lock_guard<std::mutex> l(g_m); g_preview = on; g_cmp = c; } g_cv.notify_all(); }
void EngineViewer(bool on, UINT32 w, UINT32 h) { { std::lock_guard<std::mutex> l(g_m); g_viewer = on; if (on) { g_vw = w; g_vh = h; } } g_cv.notify_all(); }
bool EngineLatest(Picture& m, Picture& c, Info& i) { std::lock_guard<std::mutex> l(g_m); i = g_info; if (!g_fresh) return false; g_fresh = false; std::swap(m, g_main); std::swap(c, g_cmpPic); return true; }

template <class G> static int files(G& g, const wchar_t* in, const wchar_t* out, const Settings& s) {
    std::vector<fs::path> L; for (auto& e : fs::directory_iterator(in)) if (e.path().extension() == L".raw") L.push_back(e.path()); std::sort(L.begin(), L.end()); fs::create_directories(out); apply(g, s); Stats st; Picture o; double t = 0; int i = 0;
    for (auto& f : L) { FILE* h = nullptr; std::vector<BYTE> r(RAWSZ); if (_wfopen_s(&h, f.c_str(), L"rb") || fread(r.data(), 1, RAWSZ, h) != (size_t)RAWSZ) return 1; fclose(h); double a = now(); st.step(r.data(), g.p, 64); st.tone(g.p, s.bright, s.boost, true); g.frame(r.data()); g.render(s.denoiser == DN_OFF, o, W, H); if (i > 2) t += now() - a; wchar_t n[30]; swprintf_s(n, L"%03d.nv12", i++); if (_wfopen_s(&h, (fs::path(out) / n).c_str(), L"wb")) return 1; fwrite(o.nv12.data(), 1, o.nv12.size(), h); fclose(h); }
    FILE* h = nullptr; if (!_wfopen_s(&h, (fs::path(out) / L"time.txt").c_str(), L"w")) { fprintf(h, "%d frames, %.1f ms each, gain %.2f\n", i, 1000 * t / std::max(i - 3, 1), g.p.Gain); fclose(h); } return 0;
}
int EngineFiles(const wchar_t* in, const wchar_t* out, const Settings& s) try {
    if (s.cpu) { auto g = std::make_unique<Cpu>(); return files(*g, in, out, s); } Gpu g; g.init(shaderText(), false); return files(g, in, out, s);
} catch (const Fail& f) { FILE* h = nullptr; if (!_wfopen_s(&h, (fs::path(out) / L"time.txt").c_str(), L"w")) { fprintf(h, "FAILED %s %08lx\n", f.what, f.h); fclose(h); } return 1; }
