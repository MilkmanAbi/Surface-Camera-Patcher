// Test viewer: opens a camera by name through Media Foundation's source reader, like most video call apps do.
//   mfread <part of name> <width> <height> <seconds>
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <stdio.h>
#include <stdlib.h>
using Microsoft::WRL::ComPtr;
#define CK(x) do { HRESULT h_ = (x); if (FAILED(h_)) { printf("%s -> %08lx\n", #x, h_); return 1; } } while (0)
int wmain(int c, wchar_t** v) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED); MFStartup(MF_VERSION); ComPtr<IMFAttributes> a; MFCreateAttributes(&a, 1); a->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
    IMFActivate** l; UINT32 n = 0; CK(MFEnumDeviceSources(a.Get(), &l, &n)); ComPtr<IMFMediaSource> s; for (UINT32 i = 0; i < n; i++) { wchar_t* t; UINT32 k; l[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &t, &k); if (!s && wcsstr(t, v[1])) { printf("%ls\n", t); CK(l[i]->ActivateObject(IID_PPV_ARGS(&s))); } } if (!s) { puts("not found"); return 1; }
    ComPtr<IMFSourceReader> r; CK(MFCreateSourceReaderFromMediaSource(s.Get(), nullptr, &r)); UINT32 w = _wtoi(v[2]), h = _wtoi(v[3]); bool ok = false;
    for (DWORD i = 0; !ok; i++) { ComPtr<IMFMediaType> t; if (FAILED(r->GetNativeMediaType(0, i, &t))) break; UINT32 x, y; GUID g; MFGetAttributeSize(t.Get(), MF_MT_FRAME_SIZE, &x, &y); t->GetGUID(MF_MT_SUBTYPE, &g); if (x == w && y == h && g == MFVideoFormat_NV12) { CK(r->SetCurrentMediaType(0, nullptr, t.Get())); ok = true; } }
    int f = 0, moved = 0; DWORD last = 0; LONGLONG t0 = 0, t1 = 0; ULONGLONG e = GetTickCount64() + _wtoi(v[4]) * 1000ull;
    while (GetTickCount64() < e) { DWORD i, fl; LONGLONG ts; ComPtr<IMFSample> x; CK(r->ReadSample(0, 0, &i, &fl, &ts, &x)); if (fl & 3) { printf("flags %lx\n", fl); break; } if (!x) continue; ComPtr<IMFMediaBuffer> b; BYTE* p; DWORD z, sum = 0; x->ConvertToContiguousBuffer(&b); b->Lock(&p, nullptr, &z); for (DWORD k = 0; k < z; k += 97) sum = sum * 31 + p[k]; b->Unlock(); moved += sum != last; last = sum; if (!f++) t0 = ts; t1 = ts; }
    printf("type %s, frames %d, changed %d, %.1f fps by timestamps\n", ok ? "NV12 as asked" : "default", f, moved, f > 1 ? (f - 1) * 1e7 / (t1 - t0) : 0.); s->Shutdown(); return 0;
}
