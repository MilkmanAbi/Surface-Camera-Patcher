#include "log.h"
#include <windows.h>
#include <shlobj.h>
#include <stdarg.h>
#include <stdio.h>
#include <mutex>
#include <string>
void Log(const wchar_t* fmt, ...) {
    static std::mutex m; std::lock_guard<std::mutex> l(m);
    static const std::wstring file = [] {
        PWSTR p = nullptr; std::wstring d; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p))) d = std::wstring(p) + L"\\SurfaceCameraPatcher"; CoTaskMemFree(p); if (d.empty()) return d;
        CreateDirectoryW(d.c_str(), nullptr); d += L"\\log.txt"; WIN32_FILE_ATTRIBUTE_DATA a; if (GetFileAttributesExW(d.c_str(), GetFileExInfoStandard, &a) && a.nFileSizeLow > 200000) MoveFileExW(d.c_str(), (d + L".old").c_str(), MOVEFILE_REPLACE_EXISTING); return d;
    }();
    FILE* f; if (file.empty() || _wfopen_s(&f, file.c_str(), L"a, ccs=UTF-8")) return; SYSTEMTIME t; GetLocalTime(&t); fwprintf(f, L"%04d-%02d-%02d %02d:%02d:%02d.%03d ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list v; va_start(v, fmt); vfwprintf(f, fmt, v); va_end(v); fputwc(L'\n', f); fclose(f);
}
