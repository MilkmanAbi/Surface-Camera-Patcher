#include "core.h"
#include "shared.h"
#include <shellapi.h>
#include <stdio.h>
#pragma comment(lib, "shell32")
static bool registerCamera(bool on) {
    std::wstring k = std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + SL8_CLSID; if (!on) { LSTATUS r = RegDeleteTreeW(HKEY_LOCAL_MACHINE, k.c_str()); return !r || r == ERROR_FILE_NOT_FOUND; } std::wstring d = AppDir() + L"\\vcam.dll", i = k + L"\\InprocServer32"; const wchar_t b[] = L"Both";
    return !RegSetKeyValueW(HKEY_LOCAL_MACHINE, k.c_str(), nullptr, REG_SZ, APP_NAME, (DWORD)(wcslen(APP_NAME) + 1) * 2) && !RegSetKeyValueW(HKEY_LOCAL_MACHINE, i.c_str(), nullptr, REG_SZ, d.c_str(), (DWORD)(d.size() + 1) * 2) && !RegSetKeyValueW(HKEY_LOCAL_MACHINE, i.c_str(), L"ThreadingModel", REG_SZ, b, sizeof b);
}
// Results of /setup and /remove go to a small text file the installer can show.
static int report(bool ok, const std::wstring& why, const wchar_t* log) { if (log) { FILE* f; if (!_wfopen_s(&f, log, L"w, ccs=UTF-8")) { fwprintf(f, L"%ls\n", ok ? L"ok" : why.c_str()); fclose(f); } } return ok ? 0 : 1; }
int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    int c; wchar_t** v = CommandLineToArgvW(GetCommandLineW(), &c); std::wstring a = c > 1 ? v[1] : L"", why; const wchar_t* log = c > 2 ? v[2] : nullptr;
    if (a == L"/service") return ServiceMain_();
    if (a == L"/check") { auto s = StockPlugin(); Plug p = PluginState(); return report(!s.empty() && p != Plug::NoCamera, L"This laptop does not have the supported Surface camera.", log); }
    if (a == L"/setup") { bool ok = PatchPlugin(why) && (registerCamera(true) || (why = L"The virtual camera could not be registered.", false)) && ServiceInstall(why); if (!ok) { std::wstring w; ServiceRemove(w); HideCamera(false); RestorePlugin(w); registerCamera(false); } return report(ok, why, log); }
    if (a == L"/remove") { bool ok = ServiceRemove(why); ok &= HideCamera(false) || CameraDevice().empty(); ok &= RestorePlugin(why); ok &= registerCamera(false); return report(ok, why, log); }
    return 0;
}
