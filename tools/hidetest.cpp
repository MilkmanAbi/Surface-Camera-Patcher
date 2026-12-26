// Experiment (run elevated): tag the camera device with session 0 for a short time, then always remove the tag.
//   hidetest <log file> <stop file> <seconds>
#include <windows.h>
#include <initguid.h>
#include <devpropdef.h>
#include <cfgmgr32.h>
#include <stdio.h>
#include <stdlib.h>
DEFINE_DEVPROPKEY(kSession, 0x83da6326, 0x97a6, 0x4088, 0x94, 0x53, 0xa1, 0x92, 0x3f, 0x57, 0x3b, 0x29, 6);   // DEVPKEY_Device_SessionId
static FILE* f;
static void show(DEVINST d, const char* w) { DWORD v = 0; ULONG n = sizeof v; DEVPROPTYPE t = 0; CONFIGRET r = CM_Get_DevNode_PropertyW(d, &kSession, &t, (BYTE*)&v, &n, 0); fprintf(f, "%s: rc %lu type %lu value %lu\n", w, r, t, v); fflush(f); }
int wmain(int c, wchar_t** v) {
    if (c < 4 || _wfopen_s(&f, v[1], L"w")) return 1;
    wchar_t list[2048]; DEVINST d = 0;
    if (CM_Get_Device_ID_ListW(L"DISPLAY\\QCOM_AVSTREAM_8480", list, 2048, CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT) || !*list || CM_Locate_DevNodeW(&d, list, 0)) { fprintf(f, "camera device not found\n"); fclose(f); return 1; }
    fprintf(f, "device %ls\n", list); show(d, "before");
    DWORD zero = 0; CONFIGRET r = CM_Set_DevNode_PropertyW(d, &kSession, DEVPROP_TYPE_UINT32, (BYTE*)&zero, sizeof zero, 0); fprintf(f, "set: rc %lu\n", r); show(d, "during"); fprintf(f, "READY\n"); fflush(f);
    for (int i = 0, n = _wtoi(v[3]) * 10; i < n && !r && GetFileAttributesW(v[2]) == INVALID_FILE_ATTRIBUTES; i++) Sleep(100);
    r = CM_Set_DevNode_PropertyW(d, &kSession, DEVPROP_TYPE_EMPTY, nullptr, 0, 0); fprintf(f, "removed: rc %lu\n", r); show(d, "after"); fprintf(f, "DONE\n"); fclose(f); return 0;
}
