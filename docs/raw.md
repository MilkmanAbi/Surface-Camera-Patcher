# Getting raw video out

Ask Windows what this camera can do and it offers processed video up to 1080p30. No raw format. The hardware does raw
all day long, and the driver is full of code for it. They just don't tell you, on a laptop you own.

## Raw dumps

Two more undocumented values in the same registry key as in [smear.md](smear.md):

- `EnableContinuousRawDump` = 1 writes every raw frame to disk.
- `EnableRawSnapshot` = 2 writes one whenever a photo is taken.

The dump did nothing at first, with no error and no log. It writes to `C:\data\test\bin\`, hardcoded, and if that folder
doesn't exist it silently gives up. A test path from some engineer's bench, in a shipping driver.

It also writes about 43 MB/s, so it's only good for proving the frames are real.

## Live raw

Qualcomm's plug-in (`QcDeviceMFT8480.dll`) has a hidden control that attaches the raw frame to each normal frame:

- property set `{5750b0df-5d77-4fc3-86ea-cb912cf8c816}`, id 6, three DWORDs: command, stream, divider
- send `1,0,0`, then `2,0,1`, before streaming starts
- the raw frame arrives as a blob, `{2f7c35ca-4d4c-4a28-b5cf-ecf88a6d545d}`, in the sample's capture metadata

It only does it when the preview stream is running, and only the camera's *sensor group* has a preview stream. Ask the
normal camera device and you get nothing, again with no error.

A frame is 1920x1080, 10 bits packed, stride 2400, 2,592,000 bytes, BGGR, black level 64.

## And then it crashes

Turn that control on with the stock plug-in and the Windows camera service dies.

The plug-in copies width x height x 2 bytes, 4,147,200. The frame is packed, so it's only 2,592,000 bytes. It runs 1.5 MB
off the end of the buffer. As far as we can tell this can't
ever have worked at 1080p, the camera's full resolution. One test run would have shown it. It shipped.

The crash also jams the kernel driver. After that no app can open the camera, restarting the service doesn't help, and only
a real restart clears it. Shut down doesn't, because Fast Startup saves the jammed driver to disk and faithfully brings it
back. We lost a reboot to that.

A normal program without admin rights can trigger all of this. Any app can knock out your camera until you restart, because
somebody got the size of a frame wrong.

## The patch

Two instructions, 8 bytes in a 24.5 MB file, so the size is the constant 2,592,000. The app looks for the code pattern
rather than trusting a file version, and refuses if it isn't an exact match.

- It patches a **copy** of the plug-in already on your laptop. The original in the driver store is never written to, and
  nothing of Qualcomm's is shipped here.
- Windows finds the plug-in through one registry entry,
  `HKLM\SOFTWARE\Classes\CLSID\{4C2331F0-66BE-4177-9841-2FCBA8CCF5CA}\InprocServer32`. That gets pointed at the copy.
- Before sending the control the app reads the active plug-in's bytes every time. If it's the stock one, it doesn't send
  it, because see above.
- After a driver update Windows points back at the stock file. The service patches the new one if it recognises it,
  otherwise it leaves it alone.

Face sign-in still works. It uses the infrared camera.

## The Surface Laptop 7

Same OV02C10 sensor, same 1920x1080 10-bit mode, same hidden control. We took apart the camera plug-in from Microsoft's
current driver package for it (`QcDeviceMFT8380.dll`, driver 1.0.4663.1300), and the same function makes the same mistake:
width x height x 2. So they shipped it on two generations of laptop and never noticed.

The bytes differ, because it was built for another chip, so the app knows both patterns. The fix is the same 8 bytes long.

What we don't know: this comes from reading the files, not from running it on a Surface Laptop 7. If the raw frames never
show up there, the app falls back to the normal picture. Its driver also has Qualcomm's motion filter, but the switch for
Surface's AI denoiser isn't in there, and neither is the denoiser. So [half of the complaining](smear.md) is about the 8 only.

## References

- [OV02C10 driver in Linux](https://github.com/torvalds/linux/blob/master/drivers/media/i2c/ov02c10.c). An open driver for
  this exact sensor, which told us more than anything from the people who sold it.
- [Surface Laptop 7 on Linux](https://github.com/bryce-hoehn/linux-surface-laptop-7/tree/main/config/OV02C10-camera), same
  sensor. The colour matrix started there.
