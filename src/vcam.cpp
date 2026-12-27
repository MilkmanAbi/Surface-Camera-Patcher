// The virtual camera other apps see. Windows' camera service loads this; it only passes on frames made by the app.

#include "shared.h"
#include <initguid.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <ks.h>
#include <ksproxy.h>
#include <ksmedia.h>
#include <sddl.h>
#include <wrl.h>
#include <algorithm>
#include <mutex>
#include <thread>
#include <vector>
using namespace Microsoft::WRL;
#define R(x) do { HRESULT h_ = (x); if (FAILED(h_)) return h_; } while (0)
static const struct { UINT32 w, h; } kSizes[] = {{1920, 1080}, {1280, 720}, {960, 540}, {640, 360}, {2560, 1440}};

// The app's frames. Never trusts sizes found in shared memory beyond the fixed slot size.
struct Feed {
    HANDLE map = nullptr, ev = nullptr, pipe = INVALID_HANDLE_VALUE; Sl8Frames* f = nullptr; ULONGLONG tried = 0; LONG64 seen = 0; bool any = false; std::vector<BYTE> last;
    void open(UINT32 w, UINT32 h) {
        last.assign((size_t)w * h * 3 / 2, 128); std::fill(last.begin(), last.begin() + (size_t)w * h, (BYTE)24); any = false; tried = 0;
        SECURITY_ATTRIBUTES sa{sizeof sa}; ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;GA;;;SY)(A;;GA;;;LS)(A;;GRGW;;;IU)", SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr);
        map = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, sizeof(Sl8Frames), SL8_MAP);
        if (map) f = (Sl8Frames*)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Sl8Frames));
        ev = CreateEventW(&sa, FALSE, FALSE, SL8_EVENT); LocalFree(sa.lpSecurityDescriptor);
        if (f) { f->magic = SL8_MAGIC; seen = f->count; }
    }
    void link(UINT32 w, UINT32 h) {
        if (pipe != INVALID_HANDLE_VALUE) { DWORD n; if (PeekNamedPipe(pipe, nullptr, 0, nullptr, &n, nullptr)) return; CloseHandle(pipe); pipe = INVALID_HANDLE_VALUE; }
        if (GetTickCount64() - tried < 500 && tried) return; tried = GetTickCount64();
        pipe = CreateFileW(SL8_PIPE, GENERIC_WRITE | FILE_READ_ATTRIBUTES | FILE_READ_DATA, 0, nullptr, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) { Sl8Hello m{SL8_MAGIC, w, h}; DWORD n; WriteFile(pipe, &m, sizeof m, &n, nullptr); }
    }
    void fetch(UINT32 w, UINT32 h) {
        if (!f || f->count == seen) return; LONG64 c = f->count; LONG i = f->latest; if (i < 0 || i >= (LONG)SL8_SLOTS || f->w[i] != w || f->h[i] != h) return;
        memcpy(last.data(), f->nv12[i], last.size()); seen = c; any = true;
    }
    void unlink() { if (pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe); pipe = INVALID_HANDLE_VALUE; tried = 0; }
    void close() { if (pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe); pipe = INVALID_HANDLE_VALUE; if (f) UnmapViewOfFile(f); f = nullptr; if (map) CloseHandle(map); map = nullptr; if (ev) CloseHandle(ev); ev = nullptr; }
};

class Source;
class Stream : public RuntimeClass<RuntimeClassFlags<ClassicCom>, ChainInterfaces<IMFMediaStream2, IMFMediaStream, IMFMediaEventGenerator>, IKsControl> {
public:
    std::mutex m; ComPtr<IMFMediaEventQueue> q; ComPtr<IMFStreamDescriptor> sd; ComPtr<IMFAttributes> at; IMFMediaSource* src = nullptr; MF_STREAM_STATE st = MF_STREAM_STATE_STOPPED;
    std::vector<ComPtr<IUnknown>> want; HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr); std::thread th; bool run = false; UINT32 w = 1920, h = 1080;
    ~Stream() { CloseHandle(wake); }
    HRESULT init(IMFMediaSource* s) {
        src = s; R(MFCreateEventQueue(&q)); R(MFCreateAttributes(&at, 4)); attrs(at.Get()); std::vector<ComPtr<IMFMediaType>> t; std::vector<IMFMediaType*> p;
        for (auto z : kSizes) { ComPtr<IMFMediaType> x; R(MFCreateMediaType(&x)); x->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); x->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12); x->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive); x->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE); x->SetUINT32(MF_MT_FIXED_SIZE_SAMPLES, TRUE);
            x->SetUINT32(MF_MT_SAMPLE_SIZE, z.w * z.h * 3 / 2); x->SetUINT32(MF_MT_DEFAULT_STRIDE, z.w); x->SetUINT32(MF_MT_AVG_BITRATE, z.w * z.h * 12 * 30); MFSetAttributeSize(x.Get(), MF_MT_FRAME_SIZE, z.w, z.h); MFSetAttributeRatio(x.Get(), MF_MT_FRAME_RATE, 30, 1); MFSetAttributeRatio(x.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
            x->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709); x->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709); x->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709); x->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235); t.push_back(x); p.push_back(x.Get()); }
        R(MFCreateStreamDescriptor(0, (DWORD)p.size(), p.data(), &sd)); attrs(sd.Get()); ComPtr<IMFMediaTypeHandler> mh; R(sd->GetMediaTypeHandler(&mh)); return mh->SetCurrentMediaType(p[0]);
    }
    static void attrs(IMFAttributes* a) { a->SetGUID(MF_DEVICESTREAM_STREAM_CATEGORY, PINNAME_VIDEO_CAPTURE); a->SetUINT32(MF_DEVICESTREAM_STREAM_ID, 0); a->SetUINT32(MF_DEVICESTREAM_FRAMESERVER_SHARED, 1); a->SetUINT32(MF_DEVICESTREAM_ATTRIBUTE_FRAMESOURCE_TYPES, MFFrameSourceTypes_Color); }
    HRESULT start(IMFMediaType* t) {
        stop(); std::lock_guard<std::mutex> l(m); if (!q) return MF_E_SHUTDOWN; if (t) MFGetAttributeSize(t, MF_MT_FRAME_SIZE, &w, &h); bool ok = false; for (auto z : kSizes) ok |= z.w == w && z.h == h; if (!ok) return MF_E_INVALIDMEDIATYPE;
        st = MF_STREAM_STATE_RUNNING; run = true; AddRef(); th = std::thread([this] { loop(); Release(); }); return q->QueueEventParamVar(MEStreamStarted, GUID_NULL, S_OK, nullptr);
    }
    void stop() {
        { std::lock_guard<std::mutex> l(m); if (!run) return; run = false; } SetEvent(wake); if (th.joinable()) { if (th.get_id() == std::this_thread::get_id()) th.detach(); else th.join(); }
        std::lock_guard<std::mutex> l(m); want.clear(); st = MF_STREAM_STATE_STOPPED; if (q) q->QueueEventParamVar(MEStreamStopped, GUID_NULL, S_OK, nullptr);
    }
    void down() { stop(); std::lock_guard<std::mutex> l(m); if (q) q->Shutdown(); q.Reset(); src = nullptr; }
    void loop() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED); Feed fd; fd.open(w, h); LONGLONG lastT = 0; ULONGLONG asked = GetTickCount64();
        for (;;) {
            { std::lock_guard<std::mutex> l(m); if (!run) break; if (!want.empty()) asked = GetTickCount64(); }
            if (GetTickCount64() - asked < 3000) fd.link(w, h); else { fd.unlink(); WaitForSingleObject(wake, 500); continue; }   // open but not asking (paused, frozen): let the camera switch off
            HANDLE hs[2] = {wake, fd.ev}; WaitForMultipleObjects(fd.ev ? 2 : 1, hs, FALSE, 33); fd.fetch(w, h);
            LONGLONG now = MFGetSystemTime(); if (now - lastT < 300000) { Sleep((DWORD)((300000 - (now - lastT)) / 10000)); now = MFGetSystemTime(); }   // at most about 30 a second; repeats the last frame when the sensor is slower
            std::lock_guard<std::mutex> l(m); if (!run) break; if (want.empty()) continue; ComPtr<IUnknown> tok = want.front(); want.erase(want.begin()); lastT = now; asked = GetTickCount64(); send(fd, tok.Get(), now);
        }
        fd.close(); CoUninitialize();
    }
    HRESULT send(Feed& fd, IUnknown* tok, LONGLONG now) {
        ComPtr<IMFMediaBuffer> b; R(MFCreate2DMediaBuffer(w, h, MFVideoFormat_NV12.Data1, FALSE, &b)); ComPtr<IMF2DBuffer2> d; R(b.As(&d)); BYTE *p, *s; LONG pitch; DWORD n; R(d->Lock2DSize(MF2DBuffer_LockFlags_Write, &p, &pitch, &s, &n));
        for (UINT32 y = 0; y < h * 3 / 2; y++) memcpy(p + (ptrdiff_t)pitch * y, fd.last.data() + (size_t)w * y, w); d->Unlock2D(); b->SetCurrentLength(w * h * 3 / 2);
        ComPtr<IMFSample> x; R(MFCreateSample(&x)); R(x->AddBuffer(b.Get())); x->SetSampleTime(now); x->SetSampleDuration(333333); if (tok) x->SetUnknown(MFSampleExtension_Token, tok); return q ? q->QueueEventParamUnk(MEMediaSample, GUID_NULL, S_OK, x.Get()) : MF_E_SHUTDOWN;
    }
    ComPtr<IMFMediaEventQueue> queue() { std::lock_guard<std::mutex> l(m); return q; }
    STDMETHODIMP GetEvent(DWORD f, IMFMediaEvent** e) override { auto x = queue(); return x ? x->GetEvent(f, e) : MF_E_SHUTDOWN; }
    STDMETHODIMP BeginGetEvent(IMFAsyncCallback* c, IUnknown* s) override { auto x = queue(); return x ? x->BeginGetEvent(c, s) : MF_E_SHUTDOWN; }
    STDMETHODIMP EndGetEvent(IMFAsyncResult* r, IMFMediaEvent** e) override { auto x = queue(); return x ? x->EndGetEvent(r, e) : MF_E_SHUTDOWN; }
    STDMETHODIMP QueueEvent(MediaEventType t, REFGUID g, HRESULT s, const PROPVARIANT* v) override { auto x = queue(); return x ? x->QueueEventParamVar(t, g, s, v) : MF_E_SHUTDOWN; }
    STDMETHODIMP GetMediaSource(IMFMediaSource** s) override { std::lock_guard<std::mutex> l(m); if (!src) return MF_E_SHUTDOWN; (*s = src)->AddRef(); return S_OK; }
    STDMETHODIMP GetStreamDescriptor(IMFStreamDescriptor** s) override { return sd.CopyTo(s); }
    STDMETHODIMP RequestSample(IUnknown* t) override { std::lock_guard<std::mutex> l(m); if (!q) return MF_E_SHUTDOWN; if (!run) return MF_E_INVALIDREQUEST; want.push_back(t); SetEvent(wake); return S_OK; }
    STDMETHODIMP SetStreamState(MF_STREAM_STATE s) override { if (s == st) return S_OK; if (s == MF_STREAM_STATE_RUNNING) return start(nullptr); if (s == MF_STREAM_STATE_STOPPED) { stop(); return S_OK; } return MF_E_INVALID_STATE_TRANSITION; }
    STDMETHODIMP GetStreamState(MF_STREAM_STATE* s) override { *s = st; return S_OK; }
    STDMETHODIMP_(NTSTATUS) KsProperty(PKSPROPERTY, ULONG, LPVOID, ULONG, ULONG*) override { return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND); }
    STDMETHODIMP_(NTSTATUS) KsMethod(PKSMETHOD, ULONG, LPVOID, ULONG, ULONG*) override { return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND); }
    STDMETHODIMP_(NTSTATUS) KsEvent(PKSEVENT, ULONG, LPVOID, ULONG, ULONG*) override { return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND); }
};

class Source : public RuntimeClass<RuntimeClassFlags<ClassicCom>, ChainInterfaces<IMFMediaSourceEx, IMFMediaSource, IMFMediaEventGenerator>, IMFGetService, IKsControl> {
public:
    std::mutex m; ComPtr<IMFMediaEventQueue> q; ComPtr<IMFPresentationDescriptor> pd; ComPtr<IMFAttributes> at; ComPtr<Stream> s; bool announced = false;
    HRESULT init(IMFAttributes* from) {
        R(MFCreateEventQueue(&q)); R(MFCreateAttributes(&at, 4)); if (from) from->CopyAllItems(at.Get()); s = Make<Stream>(); R(s->init(this)); IMFStreamDescriptor* d = s->sd.Get(); R(MFCreatePresentationDescriptor(1, &d, &pd)); R(pd->SelectStream(0));
        ComPtr<IMFSensorProfileCollection> c; ComPtr<IMFSensorProfile> p; if (SUCCEEDED(MFCreateSensorProfileCollection(&c)) && SUCCEEDED(MFCreateSensorProfile(KSCAMERAPROFILE_Legacy, 0, nullptr, &p))) { p->AddProfileFilter(0, L"((RES==;FRT<=30,1;SUT==))"); c->AddProfile(p.Get()); at->SetUnknown(MF_DEVICEMFT_SENSORPROFILE_COLLECTION, c.Get()); } return S_OK;
    }
    ComPtr<IMFMediaEventQueue> queue() { std::lock_guard<std::mutex> l(m); return q; }
    STDMETHODIMP GetEvent(DWORD f, IMFMediaEvent** e) override { auto x = queue(); return x ? x->GetEvent(f, e) : MF_E_SHUTDOWN; }
    STDMETHODIMP BeginGetEvent(IMFAsyncCallback* c, IUnknown* u) override { auto x = queue(); return x ? x->BeginGetEvent(c, u) : MF_E_SHUTDOWN; }
    STDMETHODIMP EndGetEvent(IMFAsyncResult* r, IMFMediaEvent** e) override { auto x = queue(); return x ? x->EndGetEvent(r, e) : MF_E_SHUTDOWN; }
    STDMETHODIMP QueueEvent(MediaEventType t, REFGUID g, HRESULT h, const PROPVARIANT* v) override { auto x = queue(); return x ? x->QueueEventParamVar(t, g, h, v) : MF_E_SHUTDOWN; }
    STDMETHODIMP CreatePresentationDescriptor(IMFPresentationDescriptor** p) override { return queue() ? pd->Clone(p) : MF_E_SHUTDOWN; }
    STDMETHODIMP GetCharacteristics(DWORD* c) override { *c = MFMEDIASOURCE_IS_LIVE; return queue() ? S_OK : MF_E_SHUTDOWN; }
    STDMETHODIMP Pause() override { return MF_E_INVALID_STATE_TRANSITION; }
    STDMETHODIMP Shutdown() override { ComPtr<IMFMediaEventQueue> x; { std::lock_guard<std::mutex> l(m); x.Swap(q); } if (!x) return MF_E_SHUTDOWN; s->down(); x->Shutdown(); return S_OK; }
    STDMETHODIMP Start(IMFPresentationDescriptor* p, const GUID* fmt, const PROPVARIANT* pos) override {
        if (!p || !pos) return E_INVALIDARG; if (fmt && *fmt != GUID_NULL) return MF_E_UNSUPPORTED_TIME_FORMAT; auto x = queue(); if (!x) return MF_E_SHUTDOWN; BOOL sel = FALSE; ComPtr<IMFStreamDescriptor> d; R(p->GetStreamDescriptorByIndex(0, &sel, &d)); PROPVARIANT t; PropVariantInit(&t); t.vt = VT_I8; t.hVal.QuadPart = MFGetSystemTime();
        if (sel) { ComPtr<IMFMediaTypeHandler> h; ComPtr<IMFMediaType> mt; R(d->GetMediaTypeHandler(&h)); R(h->GetCurrentMediaType(&mt)); R(x->QueueEventParamUnk(announced ? MEUpdatedStream : MENewStream, GUID_NULL, S_OK, static_cast<IMFMediaStream2*>(s.Get()))); announced = true; R(s->start(mt.Get())); } else s->stop();
        return x->QueueEventParamVar(MESourceStarted, GUID_NULL, S_OK, &t);
    }
    STDMETHODIMP Stop() override { auto x = queue(); if (!x) return MF_E_SHUTDOWN; s->stop(); PROPVARIANT t; PropVariantInit(&t); t.vt = VT_I8; t.hVal.QuadPart = MFGetSystemTime(); return x->QueueEventParamVar(MESourceStopped, GUID_NULL, S_OK, &t); }
    STDMETHODIMP GetSourceAttributes(IMFAttributes** a) override { return at.CopyTo(a); }
    STDMETHODIMP GetStreamAttributes(DWORD id, IMFAttributes** a) override { return id ? MF_E_INVALIDSTREAMNUMBER : s->at.CopyTo(a); }
    STDMETHODIMP SetD3DManager(IUnknown*) override { return S_OK; }
    STDMETHODIMP GetService(REFGUID, REFIID, LPVOID* o) override { *o = nullptr; return MF_E_UNSUPPORTED_SERVICE; }
    STDMETHODIMP_(NTSTATUS) KsProperty(PKSPROPERTY, ULONG, LPVOID, ULONG, ULONG*) override { return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND); }
    STDMETHODIMP_(NTSTATUS) KsMethod(PKSMETHOD, ULONG, LPVOID, ULONG, ULONG*) override { return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND); }
    STDMETHODIMP_(NTSTATUS) KsEvent(PKSEVENT, ULONG, LPVOID, ULONG, ULONG*) override { return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND); }
};

// Windows creates this first and asks it for the source
class Activate : public RuntimeClass<RuntimeClassFlags<ClassicCom>, ChainInterfaces<IMFActivate, IMFAttributes>> {
public:
    ComPtr<IMFAttributes> a; ComPtr<Source> s; Activate() { MFCreateAttributes(&a, 4); }
    STDMETHODIMP ActivateObject(REFIID r, void** o) override { *o = nullptr; if (!s) { auto x = Make<Source>(); R(x->init(a.Get())); s = x; } return s.CopyTo(r, o); }
    STDMETHODIMP ShutdownObject() override { if (s) s->Shutdown(); s.Reset(); return S_OK; }
    STDMETHODIMP DetachObject() override { s.Reset(); return S_OK; }
    STDMETHODIMP GetItem(REFGUID k, PROPVARIANT* v) override { return a->GetItem(k, v); }
    STDMETHODIMP GetItemType(REFGUID k, MF_ATTRIBUTE_TYPE* t) override { return a->GetItemType(k, t); }
    STDMETHODIMP CompareItem(REFGUID k, REFPROPVARIANT v, BOOL* b) override { return a->CompareItem(k, v, b); }
    STDMETHODIMP Compare(IMFAttributes* t, MF_ATTRIBUTES_MATCH_TYPE y, BOOL* b) override { return a->Compare(t, y, b); }
    STDMETHODIMP GetUINT32(REFGUID k, UINT32* v) override { return a->GetUINT32(k, v); }
    STDMETHODIMP GetUINT64(REFGUID k, UINT64* v) override { return a->GetUINT64(k, v); }
    STDMETHODIMP GetDouble(REFGUID k, double* v) override { return a->GetDouble(k, v); }
    STDMETHODIMP GetGUID(REFGUID k, GUID* v) override { return a->GetGUID(k, v); }
    STDMETHODIMP GetStringLength(REFGUID k, UINT32* n) override { return a->GetStringLength(k, n); }
    STDMETHODIMP GetString(REFGUID k, LPWSTR v, UINT32 n, UINT32* c) override { return a->GetString(k, v, n, c); }
    STDMETHODIMP GetAllocatedString(REFGUID k, LPWSTR* v, UINT32* n) override { return a->GetAllocatedString(k, v, n); }
    STDMETHODIMP GetBlobSize(REFGUID k, UINT32* n) override { return a->GetBlobSize(k, n); }
    STDMETHODIMP GetBlob(REFGUID k, UINT8* b, UINT32 n, UINT32* c) override { return a->GetBlob(k, b, n, c); }
    STDMETHODIMP GetAllocatedBlob(REFGUID k, UINT8** b, UINT32* n) override { return a->GetAllocatedBlob(k, b, n); }
    STDMETHODIMP GetUnknown(REFGUID k, REFIID r, LPVOID* o) override { return a->GetUnknown(k, r, o); }
    STDMETHODIMP SetItem(REFGUID k, REFPROPVARIANT v) override { return a->SetItem(k, v); }
    STDMETHODIMP DeleteItem(REFGUID k) override { return a->DeleteItem(k); }
    STDMETHODIMP DeleteAllItems() override { return a->DeleteAllItems(); }
    STDMETHODIMP SetUINT32(REFGUID k, UINT32 v) override { return a->SetUINT32(k, v); }
    STDMETHODIMP SetUINT64(REFGUID k, UINT64 v) override { return a->SetUINT64(k, v); }
    STDMETHODIMP SetDouble(REFGUID k, double v) override { return a->SetDouble(k, v); }
    STDMETHODIMP SetGUID(REFGUID k, REFGUID v) override { return a->SetGUID(k, v); }
    STDMETHODIMP SetString(REFGUID k, LPCWSTR v) override { return a->SetString(k, v); }
    STDMETHODIMP SetBlob(REFGUID k, const UINT8* b, UINT32 n) override { return a->SetBlob(k, b, n); }
    STDMETHODIMP SetUnknown(REFGUID k, IUnknown* u) override { return a->SetUnknown(k, u); }
    STDMETHODIMP LockStore() override { return a->LockStore(); }
    STDMETHODIMP UnlockStore() override { return a->UnlockStore(); }
    STDMETHODIMP GetCount(UINT32* n) override { return a->GetCount(n); }
    STDMETHODIMP GetItemByIndex(UINT32 i, GUID* k, PROPVARIANT* v) override { return a->GetItemByIndex(i, k, v); }
    STDMETHODIMP CopyAllItems(IMFAttributes* d) override { return a->CopyAllItems(d); }
};
class Factory : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IClassFactory> {
public:
    STDMETHODIMP CreateInstance(IUnknown* o, REFIID r, void** v) override { *v = nullptr; if (o) return CLASS_E_NOAGGREGATION; auto x = Make<Activate>(); return x ? x.CopyTo(r, v) : E_OUTOFMEMORY; }
    STDMETHODIMP LockServer(BOOL) override { return S_OK; }
};
STDAPI DllGetClassObject(REFCLSID c, REFIID r, void** v) { *v = nullptr; if (c != CLSID_SL8Cam) return CLASS_E_CLASSNOTAVAILABLE; auto f = Make<Factory>(); return f.CopyTo(r, v); }
STDAPI DllCanUnloadNow() { return Module<InProc>::GetModule().GetObjectCount() ? S_FALSE : S_OK; }
