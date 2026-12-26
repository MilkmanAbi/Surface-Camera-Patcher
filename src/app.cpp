// The tray app: owns the virtual camera, tells the service to hide the real one, keeps settings.
#include "app.h"
#include "log.h"
#include "theme.h"
#include <wtsapi32.h>
#include "core.h"
#include "shared.h"
#include <mfapi.h>
#include <mfvirtualcamera.h>
#include <sddl.h>
#include <shellapi.h>
#include <atomic>
#include <mutex>
#include <thread>
#pragma comment(lib, "ole32")
AppState g_app; HWND g_msgWnd; static HINSTANCE g_inst; static HANDLE g_quit, g_kick; static std::atomic<int> g_wantHide{1}, g_wantCam{1}; static std::atomic<bool> g_repair; static UINT g_taskbar; struct UpdMsg { int s; std::wstring ver, text; };
static const wchar_t* kReg = L"Software\\SurfaceCameraPatcher"; static const wchar_t* kRun = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
enum { T_SAVE = 1, T_UPDATE };

// ---- settings: numbers are stored as text in the user's registry
static float readF(const wchar_t* n, float d, float lo, float hi) { wchar_t b[40]{}; DWORD z = sizeof b; if (RegGetValueW(HKEY_CURRENT_USER, kReg, n, RRF_RT_REG_SZ, nullptr, b, &z)) return d; wchar_t* e; float v = wcstof(b, &e); return e == b || !(v >= lo && v <= hi) ? d : v; }
static void writeF(const wchar_t* n, float v) { wchar_t b[40]; swprintf_s(b, L"%g", v); RegSetKeyValueW(HKEY_CURRENT_USER, kReg, n, REG_SZ, b, (DWORD)(wcslen(b) + 1) * 2); }
static void load() { Settings& s = g_app.set; Settings d; for (auto& q : kSliders) s.*q.v = readF(q.key, d.*q.v, q.lo, q.hi); s.denoiser = (int)readF(L"denoiser", 0, 0, DN_COUNT - 1); s.cpu = (int)readF(L"cpu", 0, 0, 1); s.autoWb = (int)readF(L"autowb", 1, 0, 1); s.flip = (int)readF(L"flip", 0, 0, 1); Options& o = g_app.opt; o.hide = (int)readF(L"hide", 1, 0, 1); o.vcam = (int)readF(L"vcam", 1, 0, 1); o.updates = (int)readF(L"updates", 1, 0, 1); g_app.autostart = !RegGetValueW(HKEY_CURRENT_USER, kRun, SVC_NAME, RRF_RT_REG_SZ, nullptr, nullptr, nullptr); }
static void save() { Settings& s = g_app.set; for (auto& q : kSliders) writeF(q.key, s.*q.v); writeF(L"denoiser", (float)s.denoiser); writeF(L"cpu", (float)s.cpu); writeF(L"autowb", (float)s.autoWb); writeF(L"flip", (float)s.flip); writeF(L"hide", (float)g_app.opt.hide); writeF(L"vcam", (float)g_app.opt.vcam); writeF(L"updates", (float)g_app.opt.updates); }
void SettingsChanged() { EngineSettings(g_app.set); SetTimer(g_msgWnd, T_SAVE, 400, nullptr); }
void OptionsChanged() { g_wantHide = g_app.opt.hide && g_app.opt.vcam; g_wantCam = g_app.opt.vcam; SetEvent(g_kick); SetTimer(g_msgWnd, T_SAVE, 400, nullptr); }
void SetAutostart(bool on) { if (on) { std::wstring c = L"\"" + AppDir() + L"\\SurfaceCameraPatcher.exe\" /tray"; RegSetKeyValueW(HKEY_CURRENT_USER, kRun, SVC_NAME, REG_SZ, c.c_str(), (DWORD)(c.size() + 1) * 2); } else RegDeleteKeyValueW(HKEY_CURRENT_USER, kRun, SVC_NAME); g_app.autostart = on; }
void RepairPlugin() { g_repair = true; SetEvent(g_kick); }

// ---- link to the service. While it is open and asked to, the real camera stays hidden.
struct SvcMsg { bool on, hidden; DWORD plug; };
static bool ask(HANDLE p, DWORD c, SvcReply& r) { DWORD n; return WriteFile(p, &c, sizeof c, &n, nullptr) && ReadFile(p, &r, sizeof r, &n, nullptr) && n == sizeof r && r.magic == 0x43565331; }
static std::atomic<bool> g_camReady;
static void CALLBACK serviceChanged(DWORD, void*) { SetEvent(g_kick); }   // Windows says when the service stops or starts, so nothing has to poll
static void serviceLink() {
    SC_HANDLE sm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT), sv = sm ? OpenServiceW(sm, SVC_NAME, SERVICE_QUERY_STATUS) : nullptr; PSC_NOTIFICATION_REGISTRATION note = nullptr; HMODULE sh = LoadLibraryExW(L"sechost.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto sub = sh ? (decltype(&SubscribeServiceChangeNotifications))GetProcAddress(sh, "SubscribeServiceChangeNotifications") : nullptr; auto unsub = sh ? (decltype(&UnsubscribeServiceChangeNotifications))GetProcAddress(sh, "UnsubscribeServiceChangeNotifications") : nullptr; if (sv && sub && unsub && sub(sv, SC_EVENT_STATUS_CHANGE, serviceChanged, nullptr, &note)) note = nullptr;
    HANDLE p = INVALID_HANDLE_VALUE; SvcMsg last{true, true, 99}; HANDLE hs[2] = {g_quit, g_kick};
    for (;;) {
        SvcReply r{}; if (p == INVALID_HANDLE_VALUE) { p = CreateFileW(SVC_PIPE, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr); DWORD m = PIPE_READMODE_MESSAGE; if (p != INVALID_HANDLE_VALUE) SetNamedPipeHandleState(p, &m, nullptr, nullptr); }
        bool ok = p != INVALID_HANDLE_VALUE; if (ok && g_repair.exchange(false)) ok = ask(p, CMD_REPAIR, r);
        if (ok) ok = ask(p, g_wantHide && g_camReady ? CMD_HIDE : CMD_SHOW, r);   // never hide the real camera before ours exists
        if (!ok && p != INVALID_HANDLE_VALUE) { CloseHandle(p); p = INVALID_HANDLE_VALUE; }
        EngineCameraHidden(ok && r.hidden); SvcMsg now{ok, ok && r.hidden, ok ? (DWORD)r.plug : (DWORD)PluginState()}; if (now.on != last.on || now.hidden != last.hidden || now.plug != last.plug) { last = now; PostMessageW(g_msgWnd, WM_APP_STATE, 2, (LPARAM) new SvcMsg(now)); }
        if (WaitForMultipleObjects(2, hs, FALSE, ok ? 60000 : 3000) == WAIT_OBJECT_0) break;
    }
    if (note) unsub(note); if (sv) CloseServiceHandle(sv); if (sm) CloseServiceHandle(sm);
    if (p != INVALID_HANDLE_VALUE) CloseHandle(p);
}
// ---- the virtual camera, and waiting for an app to open it
struct CamMsg { bool on; HRESULT h; }; struct ViewMsg { bool on; UINT32 w, h; };
static void cameraThread() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED); MFStartup(MF_VERSION); IMFVirtualCamera* cam = nullptr; HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr), hs[2] = {g_quit, ev};
    SECURITY_ATTRIBUTES sa{sizeof sa}; ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;GA;;;OW)(A;;GA;;;SY)(A;;GRGW;;;LS)", SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr); HANDLE p = INVALID_HANDLE_VALUE;
    for (int i = 0; i < 25 && p == INVALID_HANDLE_VALUE; i++) { if (i && WaitForSingleObject(g_quit, 200) == WAIT_OBJECT_0) break; p = CreateNamedPipeW(SL8_PIPE, PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE | FILE_FLAG_OVERLAPPED, PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS, 1, 256, 256, 0, &sa); }   // a copy that just ended may still hold the name
    if (p == INVALID_HANDLE_VALUE) Log(L"no pipe for the virtual camera: %lu", GetLastError()); LocalFree(sa.lpSecurityDescriptor);
    HRESULT h = E_FAIL; auto set = [&](bool on) { if (on && !cam) { h = MFCreateVirtualCamera(MFVirtualCameraType_SoftwareCameraSource, MFVirtualCameraLifetime_Session, MFVirtualCameraAccess_CurrentUser, L"Surface Camera", SL8_CLSID, nullptr, 0, &cam); if (SUCCEEDED(h)) h = cam->Start(nullptr); if (FAILED(h) && cam) { cam->Shutdown(); cam->Release(); cam = nullptr; } } else if (!on && cam) { cam->Shutdown(); cam->Release(); cam = nullptr; h = S_OK; } g_camReady = cam != nullptr; if (cam) SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS); PostMessageW(g_msgWnd, WM_APP_STATE, 3, (LPARAM) new CamMsg{cam != nullptr, h}); SetEvent(g_kick); };
    set(p != INVALID_HANDLE_VALUE && g_wantCam); OVERLAPPED o{}; o.hEvent = ev;
    while (p != INVALID_HANDLE_VALUE) {
        ResetEvent(ev); BOOL c = ConnectNamedPipe(p, &o); DWORD e = GetLastError(); bool in = c || e == ERROR_PIPE_CONNECTED; if (!in && e != ERROR_IO_PENDING) { if (WaitForSingleObject(g_quit, 500) == WAIT_OBJECT_0) break; DisconnectNamedPipe(p); continue; }
        while (!in) { DWORD w = WaitForMultipleObjects(2, hs, FALSE, 1000); if (w == WAIT_OBJECT_0) goto done; if (w == WAIT_OBJECT_0 + 1) in = true; if ((cam != nullptr) != (g_wantCam != 0) && w == WAIT_TIMEOUT) set(g_wantCam != 0); }
        Sl8Hello m{}; DWORD n = 0; ResetEvent(ev); if (!ReadFile(p, &m, sizeof m, nullptr, &o) && GetLastError() == ERROR_IO_PENDING && WaitForMultipleObjects(2, hs, FALSE, 2000) != WAIT_OBJECT_0 + 1) CancelIo(p); GetOverlappedResult(p, &o, &n, TRUE);
        if (n == sizeof m && m.magic == SL8_MAGIC && m.w >= 160 && m.h >= 120 && m.w <= SL8_MAXW && m.h <= SL8_MAXH && !(m.w & 1) && !(m.h & 1)) {
            Log(L"an app opened the camera, %ux%u", m.w, m.h); EngineViewer(true, m.w, m.h); PostMessageW(g_msgWnd, WM_APP_STATE, 4, (LPARAM) new ViewMsg{true, m.w, m.h}); BYTE x; ResetEvent(ev); if (!ReadFile(p, &x, 1, nullptr, &o) && GetLastError() == ERROR_IO_PENDING && WaitForMultipleObjects(2, hs, FALSE, INFINITE) == WAIT_OBJECT_0) { CancelIo(p); GetOverlappedResult(p, &o, &n, TRUE); } EngineViewer(false, 0, 0); Log(L"the app closed it"); PostMessageW(g_msgWnd, WM_APP_STATE, 4, (LPARAM) new ViewMsg{false, 0, 0}); }
        DisconnectNamedPipe(p); if (WaitForSingleObject(g_quit, 0) == WAIT_OBJECT_0) break;
    }
done:
    if (p != INVALID_HANDLE_VALUE) { CancelIo(p); CloseHandle(p); } if (cam) { cam->Shutdown(); cam->Release(); } CloseHandle(ev); MFShutdown(); CoUninitialize();
}
// ---- tray
static void tray(DWORD op) { NOTIFYICONDATAW n{sizeof n}; n.hWnd = g_msgWnd; n.uID = 1; n.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP; n.uCallbackMessage = WM_APP_TRAY; n.hIcon = (HICON)LoadImageW(g_inst, ThemeTaskbarDark() ? L"WHITE" : L"BLACK", IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED); wcscpy_s(n.szTip, g_app.viewer ? APP_NAME L" - camera in use" : APP_NAME); Shell_NotifyIconW(op, &n); if (op == NIM_ADD) { n.uVersion = NOTIFYICON_VERSION_4; Shell_NotifyIconW(NIM_SETVERSION, &n); } }
static void menu() {
    POINT q; GetCursorPos(&q); HMENU m = CreatePopupMenu(); AppendMenuW(m, 0, 1, L"Open"); SetMenuDefaultItem(m, 1, FALSE); AppendMenuW(m, MF_SEPARATOR, 0, nullptr); AppendMenuW(m, g_app.opt.hide ? MF_CHECKED : 0, 2, L"Hide the built-in camera from apps"); AppendMenuW(m, g_app.set.flip ? MF_CHECKED : 0, 5, L"Mirror the picture"); AppendMenuW(m, g_app.autostart ? MF_CHECKED : 0, 3, L"Start when I sign in"); if (g_app.upd == 3) AppendMenuW(m, 0, 4, (L"Install update " + g_app.updVersion).c_str()); AppendMenuW(m, MF_SEPARATOR, 0, nullptr); AppendMenuW(m, 0, 9, L"Quit (brings back the built-in camera)");
    SetForegroundWindow(g_msgWnd); int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, q.x, q.y, 0, g_msgWnd, nullptr); DestroyMenu(m); if (c == 1) UiShow(g_inst); if (c == 2) { g_app.opt.hide ^= 1; OptionsChanged(); UiState(); } if (c == 5) { g_app.set.flip ^= 1; SettingsChanged(); UiState(); } if (c == 3) { SetAutostart(!g_app.autostart); UiState(); } if (c == 4) InstallUpdate(); if (c == 9) DestroyWindow(g_msgWnd);
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == g_taskbar && m) { tray(NIM_ADD); return 0; }
    switch (m) {
    case WM_APP_PICTURE: UiPicture(); return 0; case WM_APP_SHOW: UiShow(g_inst); return 0;
    case WM_APP_TRAY: if (LOWORD(l) == WM_CONTEXTMENU) menu(); else if (LOWORD(l) == NIN_SELECT || LOWORD(l) == NIN_KEYSELECT) UiShow(g_inst); return 0;
    case WM_APP_STATE:
        if (w == 1) { auto* u = (UpdMsg*)l; g_app.upd = u->s; if (!u->ver.empty()) g_app.updVersion = u->ver; g_app.updText = u->text; if (u->s == 3) { NOTIFYICONDATAW n{sizeof n}; n.hWnd = h; n.uID = 1; n.uFlags = NIF_INFO; wcscpy_s(n.szInfoTitle, APP_NAME); swprintf_s(n.szInfo, L"Version %ls is available. Open the app to install it.", g_app.updVersion.c_str()); n.dwInfoFlags = NIIF_RESPECT_QUIET_TIME; Shell_NotifyIconW(NIM_MODIFY, &n); } delete u; }
        if (w == 2) { auto* s = (SvcMsg*)l; g_app.service = s->on; g_app.hidden = s->hidden; g_app.plug = s->plug; delete s; } if (w == 3) { auto* c = (CamMsg*)l; g_app.vcamOn = c->on; g_app.vcamError = SUCCEEDED(c->h) ? L"" : c->h == E_ACCESSDENIED ? L"Camera access is turned off in Windows Settings." : L"Windows could not create the virtual camera."; delete c; } if (w == 4) { auto* v = (ViewMsg*)l; g_app.viewer = v->on; g_app.vw = v->w; g_app.vh = v->h; delete v; tray(NIM_MODIFY); } UiState(); return 0;
    case WM_SETTINGCHANGE: if (ThemeChanged(l)) tray(NIM_MODIFY); return 0;
    case WM_WTSSESSION_CHANGE: if (w == WTS_SESSION_LOCK || w == WTS_SESSION_UNLOCK) { g_app.locked = w == WTS_SESSION_LOCK; UiLock(); } return 0;   // no preview behind the lock screen
    case WM_TIMER: if (w == T_SAVE) { KillTimer(h, T_SAVE); save(); } if (w == T_UPDATE) { SetTimer(h, T_UPDATE, 24 * 3600 * 1000, nullptr); if (g_app.opt.updates) CheckUpdates(false); } return 0;
    case WM_CLOSE: DestroyWindow(h); return 0; case WM_ENDSESSION: if (w) save(); return 0; case WM_DESTROY: tray(NIM_DELETE); save(); PostQuitMessage(0); return 0;
    } return DefWindowProcW(h, m, w, l);
}
// The app never needs admin rights, and as administrator it could not be reached by a normal second start. If something
// started it that way, start it again as the signed-in user, with the desktop's own token.
static bool restartAsUser(bool quiet) {
    HANDLE t = nullptr; TOKEN_ELEVATION_TYPE e = TokenElevationTypeDefault; DWORD n = 0; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return false; GetTokenInformation(t, TokenElevationType, &e, sizeof e, &n); CloseHandle(t); if (e != TokenElevationTypeFull) return false;
    DWORD pid = 0; GetWindowThreadProcessId(GetShellWindow(), &pid); HANDLE p = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr, d = nullptr; bool ok = false;
    if (p && OpenProcessToken(p, TOKEN_DUPLICATE, &t)) { if (DuplicateTokenEx(t, TOKEN_QUERY | TOKEN_DUPLICATE | TOKEN_ASSIGN_PRIMARY | TOKEN_ADJUST_DEFAULT | TOKEN_ADJUST_SESSIONID, nullptr, SecurityImpersonation, TokenPrimary, &d)) { wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); std::wstring c = L"\"" + std::wstring(me) + (quiet ? L"\" /tray" : L"\""); STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{}; ok = CreateProcessWithTokenW(d, 0, me, &c[0], 0, nullptr, nullptr, &si, &pi) != 0; if (ok) { AllowSetForegroundWindow(pi.dwProcessId); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); } CloseHandle(d); } CloseHandle(t); }
    if (p) CloseHandle(p); return ok;
}
// The camera driver did not let go. Leave the process (Windows then closes our side), restart Windows' camera service through
// ours, and come back.
static void stuck(const wchar_t* what) {
    static std::atomic<bool> once; if (once.exchange(true)) Sleep(INFINITE); DWORD c = CMD_RESET, n = 0; SvcReply r{}; BOOL ok = CallNamedPipeW(SVC_PIPE, &c, sizeof c, &r, sizeof r, &n, 3000); Log(L"stuck (%ls): camera service restarted %d, restarting the app", what, ok && r.ok);
    wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); std::wstring a = L"\"" + std::wstring(me) + L"\" /restart " + std::to_wstring(GetCurrentProcessId()) + (UiVisible() ? L" show" : L""); STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{}; if (CreateProcessW(me, &a[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) AllowSetForegroundWindow(pi.dwProcessId); else Log(L"could not start again: %lu", GetLastError());
    TerminateProcess(GetCurrentProcess(), 3);
}
int AppMain(HINSTANCE inst, bool quiet) {
    if (restartAsUser(quiet)) return 0; SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);   // until the camera is ready, then just above normal
    HANDLE one = CreateMutexW(nullptr, FALSE, L"SurfaceCameraPatcher.App"); if (one && WaitForSingleObject(one, 0) == WAIT_TIMEOUT) {   // held by a living copy; one left behind by a killed copy is ours to take
        Log(L"already running, leaving it to the other copy"); if (HWND w = FindWindowW(L"SurfaceCameraPatcherTray", nullptr)) { DWORD pid; GetWindowThreadProcessId(w, &pid); AllowSetForegroundWindow(pid); if (!quiet) PostMessageW(w, WM_APP_SHOW, 0, 0); } return 0; }
    g_inst = inst; SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); g_quit = CreateEventW(nullptr, TRUE, FALSE, nullptr); g_kick = CreateEventW(nullptr, FALSE, FALSE, nullptr); g_taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW c{}; c.lpfnWndProc = proc; c.hInstance = inst; c.lpszClassName = L"SurfaceCameraPatcherTray"; RegisterClassW(&c); g_msgWnd = CreateWindowW(c.lpszClassName, APP_NAME, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr); load(); g_wantHide = g_app.opt.hide && g_app.opt.vcam; g_wantCam = g_app.opt.vcam; tray(NIM_ADD); EngineSettings(g_app.set); EngineStuck = stuck; EngineStart(g_msgWnd, WM_APP_PICTURE); std::thread a(serviceLink), b(cameraThread); SetTimer(g_msgWnd, T_UPDATE, 8000, nullptr); if (!quiet) UiShow(inst);
    WTSRegisterSessionNotification(g_msgWnd, NOTIFY_FOR_THIS_SESSION); Log(L"started, version %ls", APP_VERSION);
    MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); } UiHide(); SetEvent(g_quit); a.join(); b.join(); EngineStop(); CloseHandle(one); return 0;
}
