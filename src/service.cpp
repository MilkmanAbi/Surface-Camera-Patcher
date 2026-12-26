// Small Windows service. The real camera is hidden only while the app is connected here, so if the app closes or
// crashes the normal camera comes back by itself.
#include "core.h"
#include <sddl.h>
#include <userenv.h>
#include <wtsapi32.h>
#include <atomic>
#include <mutex>
#include <thread>
static SERVICE_STATUS_HANDLE g_h; static SERVICE_STATUS g_s{SERVICE_WIN32_OWN_PROCESS}; static HANDLE g_stop; static std::mutex g_m; static int g_want; static ULONGLONG g_left;
static void state(DWORD s) { g_s.dwCurrentState = s; g_s.dwControlsAccepted = s == SERVICE_RUNNING ? SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN | SERVICE_ACCEPT_PRESHUTDOWN | SERVICE_ACCEPT_SESSIONCHANGE : 0; g_s.dwWaitHint = 5000; SetServiceStatus(g_h, &g_s); }
// Windows holds back normal startup programs for many seconds after sign-in, so the service starts the app itself, as the
// signed-in user. Only if the user has "Start when I sign in" on, and always our own exe, never a path from the user's settings.
static bool wantsStart(HANDLE user) {
    if (!ImpersonateLoggedOnUser(user)) return false; HKEY cu = nullptr; bool on = false; if (!RegOpenCurrentUser(KEY_READ, &cu)) {
        on = !RegGetValueW(cu, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", SVC_NAME, RRF_RT_REG_SZ, nullptr, nullptr, nullptr); BYTE b[12]{}; DWORD n = sizeof b;   // the switch in Task Manager counts too
        if (!RegGetValueW(cu, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run", SVC_NAME, RRF_RT_REG_BINARY, nullptr, b, &n) && (b[0] & 1)) on = false; RegCloseKey(cu); }
    RevertToSelf(); return on;
}
static void startApp(DWORD session) {
    HANDLE t = nullptr; if (!WTSQueryUserToken(session, &t)) return; for (int i = 0; i < 20 && !wantsStart(t); i++) if (i == 19 || WaitForSingleObject(g_stop, 250) == WAIT_OBJECT_0) { CloseHandle(t); return; }   // settings can load a moment late
    std::wstring exe = AppDir() + L"\\SurfaceCameraPatcher.exe", c = L"\"" + exe + L"\" /tray"; void* env = nullptr; CreateEnvironmentBlock(&env, t, FALSE); STARTUPINFOW si{sizeof si}; si.lpDesktop = (LPWSTR)L"winsta0\\default"; PROCESS_INFORMATION pi{};
    if (CreateProcessAsUserW(t, exe.c_str(), &c[0], nullptr, nullptr, FALSE, HIGH_PRIORITY_CLASS | (env ? CREATE_UNICODE_ENVIRONMENT : 0), env, AppDir().c_str(), &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); } if (env) DestroyEnvironmentBlock(env); CloseHandle(t);
}
static void startIfJustSignedIn() {   // the service itself may start after the user got in
    DWORD id = WTSGetActiveConsoleSessionId(), n = 0; WTSINFOW* w = nullptr; if (id == 0xFFFFFFFF || !WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, id, WTSSessionInfo, (LPWSTR*)&w, &n)) return;
    bool fresh = w->LogonTime.QuadPart && w->CurrentTime.QuadPart - w->LogonTime.QuadPart < 120 * 10000000LL; WTSFreeMemory(w); if (fresh) std::thread(startApp, id).detach();
}
static DWORD WINAPI control(DWORD c, DWORD type, void* data, void*) { if (c == SERVICE_CONTROL_SESSIONCHANGE && type == WTS_SESSION_LOGON) std::thread(startApp, ((WTSSESSION_NOTIFICATION*)data)->dwSessionId).detach(); if (c == SERVICE_CONTROL_STOP || c == SERVICE_CONTROL_SHUTDOWN || c == SERVICE_CONTROL_PRESHUTDOWN) { state(SERVICE_STOP_PENDING); SetEvent(g_stop); } return NO_ERROR; }
static void want(int d) { std::lock_guard<std::mutex> l(g_m); g_want += d; if (g_want > 0) HideCamera(true); else HideCamera(false); }
static bool io(HANDLE p, void* b, DWORD n, bool wr, HANDLE ev) {   // finishes early when the service stops
    OVERLAPPED o{}; o.hEvent = ev; ResetEvent(ev); DWORD d = 0; BOOL r = wr ? WriteFile(p, b, n, nullptr, &o) : ReadFile(p, b, n, nullptr, &o); if (!r && GetLastError() != ERROR_IO_PENDING) return false;
    HANDLE h[2] = {ev, g_stop}; if (WaitForMultipleObjects(2, h, FALSE, INFINITE) != WAIT_OBJECT_0) { CancelIo(p); GetOverlappedResult(p, &o, &d, TRUE); return false; } return GetOverlappedResult(p, &o, &d, FALSE) && d == n;
}
static std::atomic<int> g_clients;
static void client(HANDLE p) {
    HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr); bool hiding = false; DWORD c = 0;
    while (io(p, &c, sizeof c, false, ev)) {
        SvcReply r{0x43565331}; std::wstring why; r.ok = 1;
        if (c == CMD_HIDE && !hiding) { if (PluginState() == Plug::Ours) { hiding = true; want(1); r.ok = CameraHidden(); } else r.ok = 0; }
        else if (c == CMD_SHOW && hiding) { hiding = false; want(-1); }
        else if (c == CMD_REPAIR) { std::lock_guard<std::mutex> l(g_m); r.ok = PatchPlugin(why); }
        else if (c == CMD_RESET) { static ULONGLONG last; std::lock_guard<std::mutex> l(g_m); ULONGLONG t = GetTickCount64(); r.ok = !last || t - last > 10000; if (r.ok) { last = t; r.ok = StopCameraService(); } }   // the camera is stuck
        else if (c == 0 || c > CMD_RESET) r.ok = 0;
        r.plug = PluginState(); r.hidden = CameraHidden(); if (!io(p, &r, sizeof r, true, ev)) break;
    }
    if (hiding) want(-1); CloseHandle(ev); DisconnectNamedPipe(p); CloseHandle(p); g_clients--;
}
static void WINAPI entry(DWORD, wchar_t**) {
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr); g_h = RegisterServiceCtrlHandlerExW(SVC_NAME, control, nullptr); state(SERVICE_START_PENDING); HideCamera(false);
    // after a driver update Windows points back at the stock plug-in: patch the new one, or leave it alone if it is not recognised
    std::wstring why; if (PluginState() != Plug::Ours) PatchPlugin(why);
    SECURITY_ATTRIBUTES sa{sizeof sa}; ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;IU)", SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr); state(SERVICE_RUNNING); startIfJustSignedIn(); bool first = true; HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    for (;;) {
        HANDLE p = CreateNamedPipeW(SVC_PIPE, PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | (first ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0), PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS, 8, 64, 64, 0, &sa); first = false;
        if (p == INVALID_HANDLE_VALUE) { if (WaitForSingleObject(g_stop, 2000) == WAIT_OBJECT_0) break; continue; }
        OVERLAPPED o{}; o.hEvent = ev; ResetEvent(ev); BOOL r = ConnectNamedPipe(p, &o); DWORD e = GetLastError(); if (!r && e == ERROR_IO_PENDING) { HANDLE h[2] = {ev, g_stop}; if (WaitForMultipleObjects(2, h, FALSE, INFINITE) != WAIT_OBJECT_0) { CancelIo(p); DWORD d; GetOverlappedResult(p, &o, &d, TRUE); CloseHandle(p); break; } } else if (!r && e != ERROR_PIPE_CONNECTED) { CloseHandle(p); continue; }
        g_clients++; std::thread(client, p).detach();
    }
    for (int i = 0; i < 40 && g_clients; i++) Sleep(50); HideCamera(false); LocalFree(sa.lpSecurityDescriptor); state(SERVICE_STOPPED);
}
int ServiceMain_() { SERVICE_TABLE_ENTRYW t[] = {{(LPWSTR)SVC_NAME, entry}, {nullptr, nullptr}}; return StartServiceCtrlDispatcherW(t) ? 0 : 1; }
bool ServiceInstall(std::wstring& why) {
    SC_HANDLE m = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS); if (!m) { why = L"Administrator rights are needed."; return false; } wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); std::wstring cmd = L"\"" + std::wstring(me) + L"\" /service";
    SC_HANDLE s = CreateServiceW(m, SVC_NAME, APP_NAME, SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL, cmd.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr);
    if (!s && GetLastError() == ERROR_SERVICE_EXISTS) { s = OpenServiceW(m, SVC_NAME, SERVICE_ALL_ACCESS); if (s) ChangeServiceConfigW(s, SERVICE_NO_CHANGE, SERVICE_AUTO_START, SERVICE_NO_CHANGE, cmd.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr); }
    bool ok = false; if (s) { SERVICE_DESCRIPTIONW d{(LPWSTR)L"Hides the built-in camera while Surface Camera Patcher is running, and shows it again when it is not."}; ChangeServiceConfig2W(s, SERVICE_CONFIG_DESCRIPTION, &d); SC_ACTION a = {SC_ACTION_RESTART, 2000}; SERVICE_FAILURE_ACTIONSW f{86400, nullptr, nullptr, 1, &a};   /* every time: starting is what brings a hidden camera back */ ChangeServiceConfig2W(s, SERVICE_CONFIG_FAILURE_ACTIONS, &f); ok = StartServiceW(s, 0, nullptr) || GetLastError() == ERROR_SERVICE_ALREADY_RUNNING; CloseServiceHandle(s); }
    if (!ok) why = L"The background service could not be started."; CloseServiceHandle(m); return ok;
}
bool ServiceRemove(std::wstring& why) {
    SC_HANDLE m = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT), s = m ? OpenServiceW(m, SVC_NAME, SERVICE_STOP | SERVICE_QUERY_STATUS | DELETE) : nullptr; if (!s) { if (m) CloseServiceHandle(m); return GetLastError() == ERROR_SERVICE_DOES_NOT_EXIST || m; }
    SERVICE_STATUS st{}; ControlService(s, SERVICE_CONTROL_STOP, &st); for (int i = 0; i < 100; i++) { QueryServiceStatus(s, &st); if (st.dwCurrentState == SERVICE_STOPPED) break; Sleep(100); } bool ok = DeleteService(s); CloseServiceHandle(s); CloseServiceHandle(m); if (!ok) why = L"The background service could not be removed."; return ok;
}
