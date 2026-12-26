# Why the stock picture is so bad

The sensor is fine. We checked: in raw frames the noise in one frame has nothing to do with the noise in the next, so
nothing has been blended before it leaves the sensor. Every smear is added afterwards, in software, on purpose.

There are two things doing it, stacked on top of each other.

## 1. Surface's AI denoiser

`SurfaceEnhancedDenoiser.dll`. Microsoft sells this as AI Noise Reduction. It kicks in when it's dark, which is when you
need it, and it's the worst part of the whole camera.

Wave your hand in a dim room and the fingers you had a moment ago stay in the air for several frames. Skin goes waxy and
crunchy. It hides noise by holding on to old picture, then doesn't let go when the scene has moved on.

The ordinary denoising underneath it looks better. Turn the AI off and change nothing else, and the picture improves.
Somebody trained a model, shipped it on a flagship laptop, and made the camera worse than not having it.

## 2. Qualcomm's motion filter (MCTF)

MCTF is motion compensated temporal filtering. This is the one that copies and pastes. It guesses where each piece of the
picture moved, takes the matching piece from old frames, drags it over and blends it in.

When it guesses right you get less noise. In the dark, with a hand moving, it guesses wrong, and you are looking at
patches of an old palm stuck onto a new one, with your face showing through your fingers. It isn't live video of your
hand any more. It's a collage.

It isn't AI, just an old idea used where it falls apart. It also keeps running after you turn the AI part off, so for a
while it looked like our fix hadn't worked.

| In the dark | Fingers while moving | Face behind the hand |
|---|---|---|
| stock | ghost fingers for several frames | mixed into the hand |
| AI off | see-through, smeared | bleeds through the hand |
| AI off, MCTF off | separate, clean edges | stays behind it |
| both off, HDR off | the same, about half the flicker | stays behind it |

HDR isn't guilty of the smearing. It just adds flicker in the dark.

## The switches exist. Nobody tells you

The driver reads these DWORDs from `HKLM\SYSTEM\CurrentControlSet\Control\Qualcomm\Camera` when the camera device
restarts. The key doesn't exist by default and we found no Windows documentation for it.

| Value | What it does |
|---|---|
| `DisableSurfaceDenoiser` = 1 | turns off the AI denoiser |
| `EnableMCTF` = 0 | turns off the patch dragging |
| `EnableEva` = 0 | supposed to turn off motion tracking. Crashed our test program. Leave it |

Qualcomm documents the MCTF switch for its Linux boards. On the laptop you paid for, you get to find it with a disassembler.

## The official switch is half a switch

Windows does have a documented control for turning off temporal denoising, and the driver accepts it. But:

- It resets every time an app closes the camera. There's no switch anywhere in Settings.
- You can save it as a default through `IMFCameraConfigurationManager`. That works.
- Doing the same for HDR returns success and does nothing. No error, just ignored.
- Set after the stream has started it's a mild version (flicker 0.8, stock is 0.6). Set before, it's far grainier (4.7).
  Same control, same value, and nothing mentions that the order matters.
- Dark smearing was still there with it on.

This patcher uses none of that. It skips the lot and starts from raw.
