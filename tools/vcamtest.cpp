// Test: make the virtual camera from a normal, un-elevated program and feed it a moving test pattern.
//   vcamtest <seconds>
#include "../src/shared.h"
#include <mfapi.h>
#include <mfvirtualcamera.h>
#include <sddl.h>
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
int main(int c, char** v) {
    setvbuf(stdout, nullptr, _IONBF, 0); int secs = c > 1 ? atoi(v[1]) : 20; CoInitializeEx(nullptr, COINIT_MULTITHREADED); MFStartup(MF_VERSION); ULONGLONG end = GetTickCount64() + secs * 1000ull;
    SECURITY_ATTRIBUTES sa{sizeof sa}; ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;GA;;;OW)(A;;GA;;;SY)(A;;GRGW;;;LS)", SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr);
    HANDLE p = CreateNamedPipeW(SL8_PIPE, PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE | FILE_FLAG_OVERLAPPED, PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS, 1, 256, 256, 0, &sa); if (p == INVALID_HANDLE_VALUE) { printf("pipe failed %lu\n", GetLastError()); return 1; }
    IMFVirtualCamera* cam = nullptr; HRESULT h = MFCreateVirtualCamera(MFVirtualCameraType_SoftwareCameraSource, MFVirtualCameraLifetime_Session, MFVirtualCameraAccess_CurrentUser, L"Surface Camera (clean)", SL8_CLSID, nullptr, 0, &cam); printf("create %08lx\n", h); if (FAILED(h)) return 1;
    h = cam->Start(nullptr); printf("start %08lx\n", h); if (FAILED(h)) return 1; HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    while (GetTickCount64() < end) {
        OVERLAPPED o{}; o.hEvent = ev; ResetEvent(ev); if (!ConnectNamedPipe(p, &o) && GetLastError() == ERROR_IO_PENDING) { if (WaitForSingleObject(ev, (DWORD)std::max((LONGLONG)(end - GetTickCount64()), 0LL)) != WAIT_OBJECT_0) { CancelIo(p); break; } }
        Sl8Hello m{}; DWORD n = 0; ResetEvent(ev); if (!ReadFile(p, &m, sizeof m, nullptr, &o) && GetLastError() == ERROR_IO_PENDING) WaitForSingleObject(ev, 2000); GetOverlappedResult(p, &o, &n, FALSE); printf("viewer wants %ux%u\n", m.w, m.h);
        HANDLE mp = OpenFileMappingW(FILE_MAP_WRITE | FILE_MAP_READ, FALSE, SL8_MAP), e = OpenEventW(EVENT_MODIFY_STATE, FALSE, SL8_EVENT); Sl8Frames* f = mp ? (Sl8Frames*)MapViewOfFile(mp, FILE_MAP_WRITE | FILE_MAP_READ, 0, 0, sizeof(Sl8Frames)) : nullptr; if (!f || !e || m.magic != SL8_MAGIC) printf("shared frames unavailable %lu\n", GetLastError()); int k = 0;
        while (f && e && m.w <= SL8_MAXW && m.h <= SL8_MAXH && GetTickCount64() < end) {
            LONG s = (f->latest + 1) % SL8_SLOTS; BYTE* y = f->nv12[s]; for (UINT32 j = 0; j < m.h; j++) for (UINT32 i = 0; i < m.w; i++) y[j * m.w + i] = (BYTE)(i / 8 % 200 + 20); UINT32 bx = k * 16 % (m.w - 100); for (UINT32 j = 100; j < 200; j++) memset(y + j * m.w + bx, 235, 100);
            memset(y + m.w * m.h, 128, m.w * m.h / 2); for (UINT32 j = m.h / 4; j < m.h / 2; j++) for (UINT32 i = 0; i < m.w; i += 2) y[m.w * m.h + j * m.w + i + 1] = 200; f->w[s] = m.w; f->h[s] = m.h; f->latest = s; InterlockedIncrement64(&f->count); SetEvent(e); k++; Sleep(33); if (!PeekNamedPipe(p, nullptr, 0, nullptr, &n, nullptr)) break; }
        printf("viewer left after %d frames\n", k); if (f) UnmapViewOfFile(f); if (mp) CloseHandle(mp); if (e) CloseHandle(e); DisconnectNamedPipe(p);
    }
    cam->Shutdown(); cam->Release(); puts("camera removed"); return 0;
}
