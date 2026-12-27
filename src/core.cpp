#include "core.h"
#include <initguid.h>
#include <devpkey.h>
#include <cfgmgr32.h>
#include <setupapi.h>
#include <vector>
DEFINE_DEVPROPKEY(kSession, 0x83da6326, 0x97a6, 0x4088, 0x94, 0x53, 0xa1, 0x92, 0x3f, 0x57, 0x3b, 0x29, 6);   // DEVPKEY_Device_SessionId
static const wchar_t* kKey = L"SOFTWARE\\Classes\\CLSID\\{4C2331F0-66BE-4177-9841-2FCBA8CCF5CA}\\InprocServer32";
// The Snapdragon Surface Laptop 8 and 7. Same camera sensor and same Qualcomm code, built for a different chip.
static const wchar_t* kDlls[] = {L"QcDeviceMFT8480.dll", L"QcDeviceMFT8380.dll"};
static const wchar_t* kIds[] = {L"DISPLAY\\QCOM_AVSTREAM_8480", L"DISPLAY\\QCOM_AVSTREAM_8380"};

// The live raw path copies width*height*2 bytes out of a smaller buffer and crashes. The fix replaces that size with the
// real one (1920x1080, 10 bit packed, 2400 bytes a row = 2592000). Found by the code around it, which must match exactly once.
struct Spot { BYTE before[16], stock[8], fixed[8], after[8]; };
static const Spot kSpots[] = {
    {{0x49,0x7d,0x40,0x91,0x48,0x7d,0x40,0x91,0x29,0x5d,0x47,0xb9,0x08,0x59,0x47,0xb9}, {0x28,0x7d,0x08,0x1b,0x13,0x79,0x1f,0x53}, {0x13,0xa0,0x91,0x52,0xf3,0x04,0xa0,0x72}, {0x73,0x0a,0x00,0x34,0x08,0x00,0x80,0x12}},   // 8480
    {{0x49,0x4d,0x40,0x91,0x48,0x4d,0x40,0x91,0x29,0xd5,0x44,0xb9,0x08,0xd1,0x44,0xb9}, {0x28,0x7d,0x08,0x1b,0x17,0x79,0x1f,0x53}, {0x17,0xa0,0x91,0x52,0xf7,0x04,0xa0,0x72}, {0x77,0x0a,0x00,0x34,0x08,0x00,0x80,0x12}},   // 8380
};

std::wstring AppDir() { wchar_t b[MAX_PATH]; GetModuleFileNameW(nullptr, b, MAX_PATH); std::wstring s = b; return s.substr(0, s.rfind(L'\\')); }
static std::wstring expand(const std::wstring& s) { wchar_t b[1024]; DWORD n = ExpandEnvironmentStringsW(s.c_str(), b, 1024); return n && n <= 1024 ? b : s; }
static bool same(const std::wstring& a, const std::wstring& b) { return CompareStringOrdinal(expand(a).c_str(), -1, expand(b).c_str(), -1, TRUE) == CSTR_EQUAL; }
static bool readAll(const std::wstring& f, std::vector<BYTE>& o) {
    HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER z{}; GetFileSizeEx(h, &z); bool ok = z.QuadPart > 0 && z.QuadPart < 256 << 20; if (ok) { o.resize((size_t)z.QuadPart); DWORD n = 0; ok = ReadFile(h, o.data(), (DWORD)o.size(), &n, nullptr) && n == o.size(); } CloseHandle(h); return ok;
}
// 1 stock, 2 fixed, 0 not recognised (missing, or not exactly one match)
static int inspect(const std::vector<BYTE>& b, size_t* at = nullptr, const Spot** spot = nullptr) {
    int kind = 0, hits = 0; if (b.size() < sizeof(Spot)) return 0;
    for (size_t i = 0; i + 32 <= b.size(); i += 4) for (auto& s : kSpots) if (b[i] == s.before[0] && !memcmp(&b[i], s.before, 16) && !memcmp(&b[i + 24], s.after, 8)) {
        bool stock = !memcmp(&b[i + 16], s.stock, 8), fixed = !memcmp(&b[i + 16], s.fixed, 8); if (stock || fixed) { hits++; kind = stock ? 1 : 2; if (at) *at = i + 16; if (spot) *spot = &s; } }
    return hits == 1 ? kind : 0;
}
std::wstring CameraDevice() { for (auto id : kIds) { wchar_t l[2048]{}; if (CM_Get_Device_ID_ListW(id, l, 2048, CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT) == CR_SUCCESS && *l) return l; } return L""; }
// While hidden, the camera is missing from every device list in the user's session, even for administrators. Only its registry entry shows.
bool CameraHiddenFromHere() {
    if (!CameraDevice().empty()) return false; bool known = false; for (auto id : kIds) { HKEY k; if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE, (std::wstring(L"SYSTEM\\CurrentControlSet\\Enum\\") + id).c_str(), 0, KEY_READ, &k)) { RegCloseKey(k); known = true; } } if (!known) return false;
    SC_HANDLE m = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT), s = m ? OpenServiceW(m, SVC_NAME, SERVICE_QUERY_STATUS) : nullptr; bool ours = s != nullptr; if (s) CloseServiceHandle(s); if (m) CloseServiceHandle(m); return ours;
}
// The service shows the camera whenever it starts or stops, so start it if needed and then stop it.
void UnhideThroughService() {
    if (!CameraHiddenFromHere()) return; SC_HANDLE m = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT), s = m ? OpenServiceW(m, SVC_NAME, SERVICE_START | SERVICE_STOP | SERVICE_QUERY_STATUS) : nullptr; SERVICE_STATUS st{};
    auto wait = [&](DWORD w) { for (int i = 0; i < 100; i++) { if (QueryServiceStatus(s, &st) && st.dwCurrentState == w) return; Sleep(100); } };
    if (s) { if (QueryServiceStatus(s, &st) && st.dwCurrentState == SERVICE_STOPPED) { StartServiceW(s, 0, nullptr); wait(SERVICE_RUNNING); } ControlService(s, SERVICE_CONTROL_STOP, &st); wait(SERVICE_STOPPED); CloseServiceHandle(s); } if (m) CloseServiceHandle(m); for (int i = 0; i < 20 && CameraDevice().empty(); i++) Sleep(100);
}
bool SensorPowered() {
    ULONG n = 0; if (CM_Get_Device_ID_List_SizeW(&n, L"ACPI", CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT)) return false; std::vector<wchar_t> b(n + 1); if (CM_Get_Device_ID_ListW(L"ACPI", b.data(), n, CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT)) return false;
    for (wchar_t* s = b.data(); *s; s += wcslen(s) + 1) if (wcsstr(s, L"VEN_OVTI&DEV_02C1")) { DEVINST d; CM_POWER_DATA p{}; ULONG k = sizeof p; DEVPROPTYPE t; if (!CM_Locate_DevNodeW(&d, s, 0) && !CM_Get_DevNode_PropertyW(d, &DEVPKEY_Device_PowerData, &t, (BYTE*)&p, &k, 0)) return p.PD_MostRecentPowerState == PowerDeviceD0; } return false;
}
// The raw format here is that of the OmniVision OV02C10, the 1080p camera in the Surface Laptop 7 and 8.
bool SensorSupported() { ULONG n = 0; if (CM_Get_Device_ID_List_SizeW(&n, L"ACPI", CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT)) return false; std::vector<wchar_t> b(n + 1); if (CM_Get_Device_ID_ListW(L"ACPI", b.data(), n, CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT)) return false; for (wchar_t* s = b.data(); *s; s += wcslen(s) + 1) if (wcsstr(s, L"VEN_OVTI&DEV_02C1") || wcsstr(s, L"OVTI02C1")) return true; return false; }
bool DriverSupported() { std::vector<BYTE> b; auto s = StockPlugin(); return !s.empty() && readAll(s, b) && inspect(b) == 1; }
static DEVINST node() { auto d = CameraDevice(); DEVINST n = 0; return !d.empty() && CM_Locate_DevNodeW(&n, &d[0], CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS ? n : 0; }
std::wstring StockPlugin() {
    DEVINST d = node(); if (!d) return L""; wchar_t inf[MAX_PATH]{}, path[MAX_PATH]{}; ULONG n = sizeof inf; DEVPROPTYPE t; if (CM_Get_DevNode_PropertyW(d, &DEVPKEY_Device_DriverInfPath, &t, (BYTE*)inf, &n, 0)) return L"";
    if (!SetupGetInfDriverStoreLocationW(inf, nullptr, nullptr, path, MAX_PATH, nullptr)) return L""; std::wstring s = path; s = s.substr(0, s.rfind(L'\\') + 1); for (auto n : kDlls) if (GetFileAttributesW((s + n).c_str()) != INVALID_FILE_ATTRIBUTES) return s + n; return L"";
}
std::wstring ActivePlugin() { wchar_t b[1024]{}; DWORD n = sizeof b; return RegGetValueW(HKEY_LOCAL_MACHINE, kKey, nullptr, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, b, &n) ? L"" : b; }
bool PluginIsPatched(const std::wstring& f) { std::vector<BYTE> b; return readAll(f, b) && inspect(b) == 2; }
static bool isOurs(const std::wstring& f) { for (auto n : kDlls) if (same(f, AppDir() + L"\\camera\\" + n)) return true; return false; }
Plug PluginState() {
    if (CameraDevice().empty()) return Plug::NoCamera; std::vector<BYTE> b; auto a = ActivePlugin(); if (a.empty() || !readAll(a, b)) return Plug::Unknown;
    int k = inspect(b); return k == 1 ? Plug::Stock : k != 2 ? Plug::Unknown : isOurs(a) ? Plug::Ours : Plug::OtherPatched;
}
static bool point(const std::wstring& f) {
    std::wstring v = f, w = expand(L"%SystemRoot%"); if (_wcsnicmp(v.c_str(), w.c_str(), w.size()) == 0) v = L"%SystemRoot%" + v.substr(w.size());
    HKEY k; if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kKey, 0, KEY_SET_VALUE, &k)) return false; LONG r = RegSetValueExW(k, nullptr, 0, REG_EXPAND_SZ, (const BYTE*)v.c_str(), (DWORD)(v.size() + 1) * 2); RegCloseKey(k); return !r;
}
bool StopCameraService() {   // it holds the plug-in open; Windows starts it again when a camera is used
    SC_HANDLE m = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT), s = m ? OpenServiceW(m, L"FrameServer", SERVICE_STOP | SERVICE_QUERY_STATUS) : nullptr; bool ok = false;
    if (s) { SERVICE_STATUS st{}; ControlService(s, SERVICE_CONTROL_STOP, &st); for (int i = 0; i < 80 && !ok; i++) { QueryServiceStatus(s, &st); ok = st.dwCurrentState == SERVICE_STOPPED; if (!ok) { Sleep(100); if (i % 10 == 9) ControlService(s, SERVICE_CONTROL_STOP, &st); } } CloseServiceHandle(s); }
    if (m) CloseServiceHandle(m); return ok;
}
bool PatchPlugin(std::wstring& why) {
    auto src = StockPlugin(); if (src.empty()) { why = L"This laptop does not have the supported Surface camera driver."; return false; }
    std::vector<BYTE> b; size_t at = 0; const Spot* spot = nullptr; if (!readAll(src, b)) { why = L"The camera plug-in could not be read."; return false; }
    if (inspect(b, &at, &spot) != 1) { why = L"This version of the camera driver is not supported yet. Nothing was changed."; return false; }
    auto dir = AppDir() + L"\\camera", dst = dir + src.substr(src.rfind(L'\\')); memcpy(&b[at], spot->fixed, sizeof spot->fixed); std::vector<BYTE> have; bool ready = readAll(dst, have) && have == b;
    if (ready && same(ActivePlugin(), dst)) return true;
    if (!StopCameraService()) { why = L"The camera is busy. Close apps that use it and try again."; return false; }
    if (!ready) {
        CreateDirectoryW(dir.c_str(), nullptr); std::wstring from = src.substr(0, src.rfind(L'\\') + 1), tmp = dst + L".new";
        for (auto n : {L"eva.dll", L"SurfaceCameraTelemetryAdapter.dll"}) if (GetFileAttributesW((from + n).c_str()) != INVALID_FILE_ATTRIBUTES && !CopyFileW((from + n).c_str(), (dir + L"\\" + n).c_str(), FALSE)) { why = L"The camera plug-in's helper files could not be copied."; return false; }
        HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); DWORD n = 0; bool ok = h != INVALID_HANDLE_VALUE && WriteFile(h, b.data(), (DWORD)b.size(), &n, nullptr) && n == b.size() && FlushFileBuffers(h); if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        if (!ok || !MoveFileExW(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { DeleteFileW(tmp.c_str()); why = L"The patched copy could not be saved."; return false; }
    }
    if (!PluginIsPatched(dst)) { why = L"The patched copy did not pass its check. Nothing was switched on."; return false; }
    RegSetKeyValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\SurfaceCameraPatcher", L"OriginalPlugin", REG_SZ, src.c_str(), (DWORD)(src.size() + 1) * 2);
    if (!point(dst)) { why = L"Windows did not accept the patched copy."; return false; } return true;
}
bool RestorePlugin(std::wstring& why) {
    auto s = StockPlugin(); if (s.empty()) {   // no camera device right now: use the path noted when patching, if that file is still an original
        wchar_t p[1024]{}; DWORD n = sizeof p; std::vector<BYTE> b; if (!RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\SurfaceCameraPatcher", L"OriginalPlugin", RRF_RT_REG_SZ, nullptr, p, &n) && readAll(p, b) && inspect(b) == 1) s = p; }
    if (s.empty()) { why = L"The original camera plug-in was not found."; return false; } if (same(ActivePlugin(), s)) return true;
    if (!point(s)) { why = L"The original camera plug-in could not be put back."; return false; } StopCameraService(); return true;
}
bool CameraHidden() { DEVINST d = node(); DWORD v = 0; ULONG n = sizeof v; DEVPROPTYPE t = 0; return d && !CM_Get_DevNode_PropertyW(d, &kSession, &t, (BYTE*)&v, &n, 0) && t == DEVPROP_TYPE_UINT32 && v == 0; }
bool HideCamera(bool hide) { DEVINST d = node(); if (!d) return false; if (CameraHidden() == hide) return true; DWORD zero = 0; return !CM_Set_DevNode_PropertyW(d, &kSession, hide ? DEVPROP_TYPE_UINT32 : DEVPROP_TYPE_EMPTY, hide ? (BYTE*)&zero : nullptr, hide ? sizeof zero : 0, 0) && CameraHidden() == hide; }
