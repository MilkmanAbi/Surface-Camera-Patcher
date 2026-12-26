# Windows camera quirks

In no particular order of annoyance.

## Hiding a camera

We need the real camera gone from every app but still open to us. Windows has no supported way to do that. Disabling the
device disables it for us too.

Dead ends:

- `SkipCameraEnumeration`: documented, but only the USB camera driver reads it. This isn't a USB camera.
- `MSCameraFlags`: only a bookkeeping mark.
- `SCSVCamPfn`: sounds perfect. FrameServer reads it, and it did nothing useful here.

What works: set `DEVPKEY_Device_SessionId` to 0 on the camera's device node. Windows then thinks the camera belongs to
session 0, where services live, and apps in your session stop seeing it at once. The sensor group stays visible, so we can
still open that. Clear the property and the camera is back.

It hides it from *everything* in your session, admin programs included. Our own installer couldn't find the camera during an
upgrade and refused to install on the laptop it was already installed on.

A stuck tag would mean no camera, so a small service sets it only while the app is connected, and clears it when it starts,
stops or loses the app.

## Virtual cameras

`MFCreateVirtualCamera` is decent, but:

- Your code runs inside the Windows camera service as Local Service in session 0, not in your app. Frames have to get there
  through shared memory, and the camera service has to be the one to create it.
- One app at a time. The second gets `0xC00D3704`. The real camera does the same.
- A process that dies without closing the camera can leave you guessing who holds it.

## Error messages that lie

- The camera says "being used by another process" when you change a setting at the wrong moment. Nothing else is using it.
- HDR reads as off while the camera is idle, and turns itself on once video starts.
- `EnableRawStreaming` is a switch in the driver. Turn it on and no raw format appears.

## Starting at sign-in

Windows holds back programs in the `Run` key. Ours started 16 seconds after the desktop, whatever its priority. No setting
for it. So the service starts the app itself when you sign in, and still respects the switch in Task Manager.

## Installer traps (Inno Setup)

Not Inno's fault, mostly.

- `[Run]` entries happen before `ssPostInstall`, so the app started before the camera was set up.
- "Run as original user" means admin if setup was started from an admin window. The app checks and restarts itself as you.
- A normal program can't message an admin one, so a second start of the app silently did nothing.

## Two apps called Camera

Windows Camera is a Store app. Its window belongs to a different process, so closing "its" window by process does nothing,
and it keeps the camera while you wonder what does. That one cost us more time than it should have.
