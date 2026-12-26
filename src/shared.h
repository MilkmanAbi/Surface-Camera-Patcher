// What the app and the virtual camera agree on.
#pragma once
#include <windows.h>
// {7B0E5C52-3C1B-4C0E-9E0B-5A8C7D2F61A8}
static const GUID CLSID_SL8Cam = {0x7b0e5c52, 0x3c1b, 0x4c0e, {0x9e, 0x0b, 0x5a, 0x8c, 0x7d, 0x2f, 0x61, 0xa8}};
#define SL8_CLSID L"{7B0E5C52-3C1B-4C0E-9E0B-5A8C7D2F61A8}"
#define SL8_PIPE L"\\\\.\\pipe\\SL8Cam.Viewer"          // app listens; the camera connects while someone is watching
#define SL8_MAP L"Global\\SL8Cam.Frames"                // made by the camera (runs as a service), opened by the app
#define SL8_EVENT L"Global\\SL8Cam.NewFrame"
static const UINT32 SL8_MAGIC = 0x4D433853, SL8_MAXW = 1920, SL8_MAXH = 1080, SL8_SLOTS = 3, SL8_SLOT = SL8_MAXW * SL8_MAXH * 3 / 2;
struct Sl8Frames { UINT32 magic; volatile LONG latest; volatile LONG64 count; UINT32 w[SL8_SLOTS], h[SL8_SLOTS]; BYTE pad[4096 - 40]; BYTE nv12[SL8_SLOTS][SL8_SLOT]; };
struct Sl8Hello { UINT32 magic, w, h; };                // camera -> app: the picture size the watching app chose
