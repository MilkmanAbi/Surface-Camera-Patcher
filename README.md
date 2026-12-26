# Surface Laptop 8 Camera Patcher

The camera in the Surface Laptop 8 (Snapdragon) is good. The processing on top of it is not: in a dim room it smears,
copies pieces of your hand around and paints over detail.

This app takes the picture straight from the sensor, cleans it up with its own denoiser, and offers the result to every
app as a camera called **Surface Camera**.

> Early version. Tested on one laptop: Surface Laptop 8, Snapdragon X2, camera driver 702.31907.20.0, Windows 11 build 28000.
> These laptops come with one of two cameras. Only the 2 megapixel one (OmniVision OV02C10) works for now. The installer says so if
> yours has the 12 megapixel Sony IMX681, and changes nothing.

## What it does

- Reads the raw sensor data and denoises it without guessing where things moved, so nothing gets smeared or copied.
- Shows up as a normal camera in Teams, Zoom, browsers, OBS and Windows Camera.
- Hides the built-in camera while it is running. If the app closes or crashes, the built-in camera comes back.
- Turns the camera on only while an app, or its own window, is showing the picture.
- Lets you adjust everything: brightness, boost in the dark, contrast, colour, sharpness, white balance, how many frames
  are averaged, how sensitive it is to motion, smoothing, grain. Compare live with the raw sensor or with Surface's own picture.
- Runs on the graphics chip or on the processor.

## Install

Download the installer from [Releases](https://github.com/MilkmanAbi/SurfaceLaptop8-Camera-Patcher/releases). It is not
signed, so Windows will warn about it, and if Smart App Control is on, Windows may refuse to run it at all. It checks your laptop first and changes nothing if the camera or its driver is not recognised.

Remove it in Settings > Apps. That puts the original camera setup back.

## How it works

- Qualcomm's camera plug-in has an unused option that hands over raw frames. It crashes, because it copies more bytes than
  the frame has. The app makes a copy of *your own* plug-in file, corrects that one number (8 bytes) and tells Windows to use the
  copy. The original file is never changed, and no Qualcomm code is included here.
- A small Windows service hides the real camera by tagging it as belonging to another session, and only while the app is connected.
- The picture is averaged over time where the sensor's own measured noise says nothing moved, and smoothed inside the frame elsewhere.
- No drivers, no test mode, and Secure Boot stays on.

## Limits

- The sensor has 1920x1080 real pixels. The 2560x1440 option is enlarged from that: no extra detail, but video apps often compress it less.
- In a dark room the camera itself runs at about 17 frames a second with a long exposure, so fast movement blurs.
- A driver update can change the plug-in. The service patches the new one if it recognises it, otherwise it leaves it alone.
- Not made or supported by Microsoft or Qualcomm. Use it at your own risk.

## Build

Visual Studio with the ARM64 C++ tools and [Inno Setup 6](https://jrsoftware.org/isinfo.php): run `build.bat`, then
`ISCC setup.iss`. `src/shaders.hlsl` is the denoiser, `src/cpu.inc` the processor version, `src/core.cpp` the patch and hiding.

The icon is the camera from [Lucide](https://lucide.dev), ISC licence.
