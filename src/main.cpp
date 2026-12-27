#include "core.h"
#include "engine.h"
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
int AppMain(HINSTANCE, bool); void SetAutostart(bool);
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int) {
    int c; wchar_t** v = CommandLineToArgvW(GetCommandLineW(), &c); std::wstring a = c > 1 ? v[1] : L"", why; const wchar_t* log = c > 2 ? v[2] : nullptr;
    if (a == L"/service") return ServiceMain_();
    if (a == L"/status") { wchar_t b[200]; swprintf_s(b, L"camera %ls, plug-in %lu, hidden %d, stock %ls", CameraDevice().c_str(), (DWORD)PluginState(), CameraHidden(), StockPlugin().empty() ? L"missing" : L"found"); return report(false, b, log); }
    if (a == L"/check") {
        wchar_t arch[16]{}; DWORD an = sizeof arch; RegGetValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment", L"PROCESSOR_ARCHITECTURE", RRF_RT_REG_SZ, nullptr, arch, &an);
        if (_wcsicmp(arch, L"ARM64")) return report(false, L"This is for the Snapdragon Surface Laptop 7 and 8. This computer has a different processor and camera.", log);
#ifndef _M_ARM64
        return report(false, L"This is the amd64 build. The Snapdragon Surface Laptop 7 and 8 need the arm64 one.", log);
#endif
        // before installing. Hidden means an earlier version is running, and that one passed this check
        if (CameraHiddenFromHere()) return report(true, L"", log); if (StockPlugin().empty()) return report(false, L"This is not a Snapdragon Surface Laptop 7 or 8, or its camera is turned off.", log);
        if (!SensorSupported()) return report(false, L"This Surface has a different camera from the one in the Surface Laptop 7 and 8.", log);
        return report(DriverSupported(), L"This version of the camera driver is not supported yet. Install all Windows updates, restart and try again.", log);
    }
    if (a == L"/setup") { UnhideThroughService(); bool ok = PatchPlugin(why) && (registerCamera(true) || (why = L"The virtual camera could not be registered.", false)) && ServiceInstall(why); if (!ok) { std::wstring w; ServiceRemove(w); HideCamera(false); RestorePlugin(w); registerCamera(false); } return report(ok, why, log); }
    if (a == L"/remove") { UnhideThroughService(); bool ok = ServiceRemove(why); ok &= HideCamera(false) || CameraDevice().empty(); ok &= RestorePlugin(why); ok &= registerCamera(false); if (ok) RegDeleteTreeW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\SurfaceCameraPatcher"); return report(ok, why, log); }
    if (a == L"/files" && c > 3) { Settings s; for (int i = 4; i + 1 < c; i += 2) { std::wstring k = v[i]; float x = (float)_wtof(v[i + 1]); if (k == L"denoiser") s.denoiser = (int)x; else if (k == L"cpu") s.cpu = (int)x; else if (k == L"preset") { int cp = s.cpu; s = Preset((int)x); s.cpu = cp; } else for (auto& q : kSliders) if (k == q.key) s.*q.v = x; } return EngineFiles(v[2], v[3], s); }   // tests
    if (a == L"/autostart") { SetAutostart(true); return 0; }
    if (a == L"/restart") { if (HANDLE o = c > 2 ? OpenProcess(SYNCHRONIZE, FALSE, _wtoi(v[2])) : nullptr) { WaitForSingleObject(o, 10000); CloseHandle(o); } return AppMain(inst, c < 4); }
    return AppMain(inst, a == L"/tray");
}
