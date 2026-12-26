// Shows which cameras each kind of app can see. Read-only: opens nothing.
#define NOMINMAX
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <dshow.h>
#include <cfgmgr32.h>
#include <stdio.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Media.Capture.Frames.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
static void iface(const char* n, const wchar_t* s) {
    GUID g; CLSIDFromString(s, &g); ULONG z = 0;
    for (ULONG f : {0ul, 1ul}) {
        CM_Get_Device_Interface_List_SizeW(&z, &g, nullptr, f); std::wstring b(z + 1, 0); CM_Get_Device_Interface_ListW(&g, nullptr, &b[0], z, f);
        for (const wchar_t* p = b.c_str(); *p; p += wcslen(p) + 1) if (wcsstr(p, L"QCOM") || wcsstr(p, L"SGDEV") || wcsstr(p, L"VCAM")) printf("  %s %s %.70ls\n", n, f ? "all    " : "present", p);
    }
}
int main() {
    winrt::init_apartment(); MFStartup(MF_VERSION);
    puts("Media Foundation (Teams, Zoom, Chrome, Edge):");
    ComPtr<IMFAttributes> a; MFCreateAttributes(&a, 1); a->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
    IMFActivate** l = nullptr; UINT32 n = 0; MFEnumDeviceSources(a.Get(), &l, &n);
    for (UINT32 i = 0; i < n; i++) { wchar_t* s = nullptr; UINT32 c; l[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &s, &c); printf("  %ls\n", s ? s : L"?"); CoTaskMemFree(s); l[i]->Release(); }
    puts("DirectShow (OBS, older apps):");
    ComPtr<ICreateDevEnum> de; CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&de)); ComPtr<IEnumMoniker> em;
    if (de && de->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &em, 0) == S_OK) { ComPtr<IMoniker> m; while (em->Next(1, &m, nullptr) == S_OK) { ComPtr<IPropertyBag> b; VARIANT v; VariantInit(&v); if (SUCCEEDED(m->BindToStorage(nullptr, nullptr, IID_PPV_ARGS(&b))) && SUCCEEDED(b->Read(L"FriendlyName", &v, nullptr))) printf("  %ls\n", v.bstrVal); VariantClear(&v); m.Reset(); } }
    using namespace winrt::Windows;
    puts("WinRT devices (Windows Camera, Store apps):");
    for (auto d : Devices::Enumeration::DeviceInformation::FindAllAsync(Devices::Enumeration::DeviceClass::VideoCapture).get()) printf("  %ls%s\n", d.Name().c_str(), d.IsEnabled() ? "" : " (disabled)");
    puts("WinRT sensor groups:");
    for (auto g : Media::Capture::Frames::MediaFrameSourceGroup::FindAllAsync().get()) printf("  %ls (%u sources)\n", g.DisplayName().c_str(), g.SourceInfos().Size());
    puts("Registered interfaces:");
    iface("camera ", L"{e5323777-f976-4f5b-9b55-b94699c46e44}"); iface("capture", L"{65e8773d-8f56-11d0-a3b9-00a0c9223196}"); iface("video  ", L"{6994ad05-93ef-11d0-a3cc-00a0c9223196}"); iface("sensor ", L"{24e552d7-6523-47f7-a647-d3465bf1f5ca}"); iface("group  ", L"{669c7214-0a88-4311-a7f3-4e79820e33bd}");
    return 0;
}
