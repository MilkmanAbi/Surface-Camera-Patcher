// The parts that need administrator rights: patching a copy of the camera plug-in, and hiding the real camera.
#pragma once
#include <windows.h>
#include <string>
#define APP_NAME L"Surface Camera Patcher"
#define SVC_NAME L"SurfaceCameraPatcher"
#define SVC_PIPE L"\\\\.\\pipe\\SL8Cam.Service"
enum class Plug : DWORD { NoCamera, Unknown, Stock, Ours, OtherPatched };   // which plug-in Windows will load
enum : DWORD { CMD_STATUS = 1, CMD_HIDE = 2, CMD_SHOW = 3, CMD_REPAIR = 4, CMD_RESET = 5 };
struct SvcReply { DWORD magic; Plug plug; DWORD hidden; DWORD ok; };

std::wstring CameraDevice(); bool CameraHiddenFromHere(); void UnhideThroughService(); bool DriverSupported(); bool SensorSupported();                 // the camera's device id, empty when this is not a supported laptop
std::wstring StockPlugin();                  // Qualcomm's own file, inside the installed driver package
std::wstring ActivePlugin();                 // what Windows loads now
bool PluginIsPatched(const std::wstring& f); // checks the actual bytes, never just the path
Plug PluginState();
bool PatchPlugin(std::wstring& why);
bool RestorePlugin(std::wstring& why);
bool HideCamera(bool hide);                  // takes effect at once for every app in user sessions
bool CameraHidden();
int ServiceMain_();                          // run as the Windows service
bool ServiceInstall(std::wstring& why);
bool ServiceRemove(std::wstring& why);
std::wstring AppDir();
bool StopCameraService();                    // Windows starts it again when a camera is used
bool SensorPowered();                        // the camera sensor has power, so its light is on
