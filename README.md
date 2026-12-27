# Surface Camera Patcher

> I was sleep deprived and dumb last night, a bit miffed after a bad Teams call. Please just pardon my fine dumbassery.

> This project is and will be actively maintained by me until MS or Qualcomm patch their denoiser. I own a SL8, it's my dream workstation, I wanna get aa decent camera experience. Not a one-off Claude or Codex made project - AI assistance was used, a lot if not most of the code came from my own older projects, cannibalising my own code OwO

> This behaviour shouldn't be the norm on machines this expensive. Read up here [Technical breakdown, issues and MS's article](https://milkmanabi.github.io/Surface-Camera-Patcher/docs/technical.html) 

**[Easy install guide, with pictures](https://milkmanabi.github.io/Surface-Camera-Patcher/docs/)**

![The app: camera picture on the left, sliders on the right](docs/img/app.png)

> Works on Surface Laptop 8 and Surface Laptop 7, SnapDragon only. Tested on the 8 - I have yet to test on a real 7.

The Surface Laptop 8 (Snapdragon) is an S$2,500 laptop with a decent camera and horrible processing. In a dim room Microsoft's AI
leaves ghost fingers hanging in the air, and Qualcomm's motion filter pastes chunks of old video over the new. It's bad enough to
give you a headache, and Microsoft [bragged about that AI](https://techcommunity.microsoft.com/blog/surfaceitpro/from-optics-to-ai-diving-into-surface-camera-innovation/4559984). This patches that out: it takes the raw picture off the sensor, denoises it
without the nonsense, and shows up as a camera called **Surface Camera** in your apps.

## Will it work on mine?

Tested on exactly one laptop: 15 inch Surface Laptop 8, Snapdragon X2 Elite, 16 GB, 512 GB, camera driver 702.31907.20.0, Windows 11 build 28000.

- Surface Laptop 7 (Snapdragon): same camera sensor, same Qualcomm code, same bug. I checked it against Microsoft's own driver
  package for the 7 (camera driver 1.0.4663.1300), but haven't run it on one. If you have a 7, please say how it goes.
- Not for Intel models or the Surface Pro.

The installer checks and changes nothing if yours doesn't match.

## Install

Get it from [Releases](https://github.com/MilkmanAbi/Surface-Camera-Patcher/releases) and pick **Surface Camera**
in Teams, Zoom or whatever. It isn't signed, so Smart App Control blocks it, with no
"Run anyway" button. You have to turn that off first, which means Windows stops blocking all unknown apps, and on some versions
you can't turn it back on without resetting Windows. [The guide](https://milkmanabi.github.io/Surface-Camera-Patcher/docs/) shows how, with pictures.

It sits in the tray and starts when you sign in. The camera is only on while something is using it. Open the window for
the sliders.

To get rid of it, uninstall it in Settings > Apps. The original camera setup is put back.

## What it changes

- Makes a patched copy of your own Qualcomm camera plug-in (8 bytes differ) and points Windows at the copy. The original
  file isn't touched, and none of Qualcomm's code is in this repo.
- Installs a small service that hides the built-in camera while the app runs. If the app dies, the normal camera comes back.
- No kernel driver, no test mode, Secure Boot stays on.

## Known limits

- 1080p is all the sensor has. The 1440p option is just enlarged.
- In the dark the camera runs at about 17 fps, so fast movement blurs.
- One app at a time, same as the normal camera.
- A driver update can break it. If the service doesn't recognise the new driver, it leaves it alone and you get the normal camera.

Camera light stuck on, or something else odd? Open an issue and attach `%LOCALAPPDATA%\SurfaceCameraPatcher\log.txt`. It
has start and stop times only, no pictures.

Use it at your own risk. Nothing to do with Microsoft or Qualcomm.

## How any of this works

[This page](https://milkmanabi.github.io/Surface-Camera-Patcher/docs/technical.html) (or [docs](docs/README.md)) has the whole story, including everything Windows, Surface and Qualcomm did to make it harder than it needed to be.

## Build

Visual Studio with the C++ tools, and [Inno Setup 6](https://jrsoftware.org/isinfo.php).

```
build.bat
ISCC setup.iss
python tests\ghost.py build\SurfaceCameraPatcher.exe
```

`build.bat amd64` also builds, but only to keep the code honest. This camera setup only exists on Snapdragon, so that build just refuses to install anything.

MIT. The icon is from [Lucide](https://lucide.dev) (ISC).
