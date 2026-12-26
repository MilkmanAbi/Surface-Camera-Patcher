#pragma once
#include <windows.h>
#include <string>
#include "engine.h"
#include "version.h"
#define WIDE2(x) L##x
#define WIDE(x) WIDE2(x)
#ifndef APP_VERSION
#define APP_VERSION WIDE(VER_STR)
#endif
#define APP_REPO L"MilkmanAbi/SurfaceLaptop8-Camera-Patcher"
struct Options { int hide = 1, vcam = 1, updates = 1; };
struct AppState {
    Settings set; Options opt; bool autostart = false, locked = false;
    bool service = false, hidden = false, vcamOn = false, viewer = false; DWORD plug = 0; UINT32 vw = 0, vh = 0; std::wstring vcamError;
    int upd = 0;                       // 0 nothing, 1 checking, 2 up to date, 3 newer version, 4 downloading, 5 failed
    std::wstring updVersion, updText;
};
extern AppState g_app;
enum : UINT { WM_APP_PICTURE = WM_APP + 1, WM_APP_STATE, WM_APP_TRAY, WM_APP_SHOW };
void SettingsChanged();                // apply and save (saving is delayed a little)
void OptionsChanged();
void SetAutostart(bool on);
void CheckUpdates(bool byUser);
void InstallUpdate();
void RepairPlugin();
void UiShow(HINSTANCE h); void UiHide(); bool UiVisible(); void UiPicture(); void UiState(); void UiLock();
