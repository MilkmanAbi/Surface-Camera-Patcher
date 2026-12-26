// Raw camera -> denoise -> picture. Runs on its own thread, and only while somebody is watching.
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include "settings.h"
struct Picture { UINT32 w = 0, h = 0; std::vector<BYTE> nv12; };
enum { CMP_NONE, CMP_RAW, CMP_SURFACE };
struct Info { bool running = false, haveRaw = false; float fps = 0, delay = 0, gain = 0, light = 0, noise = 0, load = 0; int hist[64]{}; float mean = 0, dark = 0, blown = 0; std::wstring error; };
void EngineStart(HWND notify, UINT msg);          // msg is posted when a new picture is ready
void EngineStop();
extern void (*EngineStuck)(const wchar_t* what);  // called when the camera does not stop or start; must not return
void EngineCameraHidden(bool hidden);             // while hidden nobody else can be using the sensor
void EngineSettings(const Settings& s);
void EnginePreview(bool on, int compare);         // the app's own window is showing the picture
void EngineViewer(bool on, UINT32 w, UINT32 h);   // another app opened the virtual camera
bool EngineLatest(Picture& main, Picture& cmp, Info& info);   // false when nothing new
int EngineFiles(const wchar_t* in, const wchar_t* out, const Settings& s);   // tests: recorded frames through the same code
