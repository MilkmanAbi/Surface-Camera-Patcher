// Looks for a newer release on GitHub, and downloads and checks its installer when the user asks for it.
#include "app.h"
#include <winhttp.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <thread>
#include <atomic>
#include <mutex>
#pragma comment(lib, "winhttp")
#pragma comment(lib, "bcrypt")
#pragma comment(lib, "shell32")
extern HWND g_msgWnd; struct UpdMsg { int s; std::wstring ver, text; };
#ifdef UPDATE_URL   // test builds only: a local server
static const bool kSecure = false;
#else
#define UPDATE_URL L"https://api.github.com/repos/" APP_REPO L"/releases/latest"
static const bool kSecure = true;
#endif
static std::atomic<bool> g_busy; static std::mutex g_m; static std::string g_url, g_sums, g_name;
static void tell(int s, const std::wstring& v = L"", const std::wstring& t = L"") { PostMessageW(g_msgWnd, WM_APP_STATE, 1, (LPARAM) new UpdMsg{s, v, t}); }
static bool get(const std::wstring& url, std::string& out, size_t cap) {
    URL_COMPONENTS u{sizeof u}; wchar_t host[256], path[2048]; u.lpszHostName = host; u.dwHostNameLength = 256; u.lpszUrlPath = path; u.dwUrlPathLength = 2048; if (!WinHttpCrackUrl(url.c_str(), 0, 0, &u) || (kSecure && u.nScheme != INTERNET_SCHEME_HTTPS)) return false; bool ok = false; out.clear();
    HINTERNET s = WinHttpOpen(L"SurfaceCameraPatcher/" APP_VERSION, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0); if (s) WinHttpSetTimeouts(s, 10000, 10000, 15000, 30000); HINTERNET c = s ? WinHttpConnect(s, host, u.nPort, 0) : nullptr, r = c ? WinHttpOpenRequest(c, L"GET", path, nullptr, nullptr, nullptr, kSecure ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    if (r && WinHttpSendRequest(r, L"Accept: application/vnd.github+json, */*", (DWORD)-1, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) { DWORD code = 0, n = sizeof code; WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr); if (code == 200) for (;;) { char b[16384]; DWORD k = 0; if (!WinHttpReadData(r, b, sizeof b, &k)) break; if (!k) { ok = true; break; } out.append(b, k); if (out.size() > cap) break; } else if (code == 404) out = "404"; }
    if (r) WinHttpCloseHandle(r); if (c) WinHttpCloseHandle(c); if (s) WinHttpCloseHandle(s); return ok;
}
static std::string field(const std::string& j, const char* key, size_t from = 0, size_t* at = nullptr) { std::string k = std::string("\"") + key + "\""; size_t p = j.find(k, from); if (p == std::string::npos) return ""; p = j.find('"', j.find(':', p + k.size())); if (p == std::string::npos) return ""; size_t e = j.find('"', p + 1); if (e == std::string::npos) return ""; if (at) *at = e; return j.substr(p + 1, e - p - 1); }
static unsigned long long number(const std::string& v) { unsigned a = 0, b = 0, c = 0; const char* p = v.c_str(); if (*p == 'v' || *p == 'V') p++; if (sscanf_s(p, "%u.%u.%u", &a, &b, &c) < 2) return 0; return (unsigned long long)a << 40 | (unsigned long long)b << 20 | c; }
static std::wstring wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }
void CheckUpdates(bool byUser) {
    if (g_busy.exchange(true)) return; if (byUser) tell(1);
    std::thread([byUser] {
        std::string j; bool ok = get(UPDATE_URL, j, 4 << 20); std::string tag = ok ? field(j, "tag_name") : "", url, sums, name; std::wstring me = APP_VERSION;
        for (size_t p = 0; ok;) { size_t e = 0; std::string u = field(j, "browser_download_url", p, &e); if (u.empty()) break; p = e; std::string n = u.substr(u.rfind('/') + 1); if (n.size() > 4 && n.substr(n.size() - 4) == ".exe") { url = u; name = n; } if (n == "SHA256SUMS.txt") sums = u; }
        if (j == "404") { if (byUser) tell(2, L"", L"No releases have been published yet."); } else if (!ok || !number(tag)) { if (byUser) tell(5, L"", L"Could not reach GitHub."); }
        else if (number(tag) > number(std::string(me.begin(), me.end())) && !url.empty() && !sums.empty()) { { std::lock_guard<std::mutex> l(g_m); g_url = url; g_sums = sums; g_name = name; } tell(3, wide(tag)); } else if (byUser) tell(2, L"", L"You have the newest version."); g_busy = false;
    }).detach();
}
static std::string sha256(const std::string& d) { BYTE h[32]{}; if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)d.data(), (ULONG)d.size(), h, 32)) return ""; char o[65]; for (int i = 0; i < 32; i++) sprintf_s(o + i * 2, 3, "%02x", h[i]); return o; }
void InstallUpdate() {
    if (g_busy.exchange(true)) return; tell(4);
    std::thread([] {
        std::string u, s, n, exe, sums; { std::lock_guard<std::mutex> l(g_m); u = g_url; s = g_sums; n = g_name; } std::wstring why = L"The download failed."; bool ok = n.find_first_of("\\/:") == std::string::npos && get(wide(s), sums, 1 << 20) && get(wide(u), exe, 200 << 20);
        if (ok) { std::string h = sha256(exe); size_t p = h.empty() ? std::string::npos : sums.find(h); ok = p != std::string::npos && sums.substr(p, sums.find('\n', p) - p).find(n) != std::string::npos; if (!ok) why = L"The download did not match its checksum, so it was not run."; }
        if (ok) { wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t); std::wstring f = std::wstring(t) + wide(n); HANDLE w = CreateFileW(f.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); DWORD k = 0; ok = w != INVALID_HANDLE_VALUE && WriteFile(w, exe.data(), (DWORD)exe.size(), &k, nullptr) && k == exe.size(); if (w != INVALID_HANDLE_VALUE) CloseHandle(w); if (ok && (INT_PTR)ShellExecuteW(nullptr, L"open", f.c_str(), L"/SILENT", nullptr, SW_SHOWNORMAL) <= 32) { ok = false; why = L"The installer was not started."; } }
        if (!ok) tell(5, L"", why); g_busy = false;
    }).detach();
}
