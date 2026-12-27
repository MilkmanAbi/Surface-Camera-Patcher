# Changelog

Versions follow [semver](https://semver.org).

## 1.0.3

- Fixed the settings jumping around when you scroll past the top or bottom.
- "Reset to defaults" button on the Picture and Noise tabs. It leaves Mirror and the graphics chip or processor choice alone.
- Sliders glide to their new value when you reset or pick a preset.

For the Snapdragon Surface Laptop 7 and 8. The installer checks.

## 1.0.2

- Works on the Snapdragon Surface Laptop 7 too. Same sensor and same Qualcomm bug, checked against Microsoft's driver package for it, not yet on a real one.
- Fixed the picture freezing for about half a second every three seconds in apps that ask for one frame at a time.
- If the raw picture never arrives, you now get the normal camera picture instead of none.

For the Snapdragon Surface Laptop 7 and 8. The installer checks.

## 1.0.1

- The repo is now called Surface-Camera-Patcher. The app looks for updates there. Nothing else changed.

Only for the Snapdragon Surface Laptop 8 with the 2 MP camera. The installer checks.

## 1.0.0

First release.

- Raw sensor picture with its own denoiser, as a camera called Surface Camera.
- Hides the built-in camera while running, gives it back when it isn't.
- Sliders for everything, live compare, mirror, graphics chip or processor.
- If the camera driver stalls, the app now forces the camera off instead of leaving the light on, and restarts the Windows camera service if that isn't enough.

Only for the Snapdragon Surface Laptop 8 with the 2 MP camera. The installer checks.
