# Why the stock picture is so bad

This is an S$2,500 laptop. In a dim room its camera smears you so badly that watching yourself move gives you a headache.
Fingers turn see-through. Old hands hang in the air next to the real one. Skin looks like wet paint. That's not a faulty
unit or a bad sensor. It's the software Microsoft and Qualcomm put on top, working the way they built it.

For transparency, the laptop all of this was tested on: Surface Laptop 8 15 inch, Snapdragon X2 Elite, 16 GB memory, 512 GB
storage, about S$2,500 in Singapore.

The sensor is fine. We checked: in raw frames the noise in one frame has nothing to do with the noise in the next, so
nothing has been blended before it leaves the sensor. Every smear is added afterwards, on purpose, by two filters
stacked on top of each other.

## What was promised

Microsoft didn't hide this denoiser away. It bragged about it. Its [own post about this camera](https://techcommunity.microsoft.com/blog/surfaceitpro/from-optics-to-ai-diving-into-surface-camera-innovation/4559984) says:

> AI Noise Reduction (AINR) cleans the noise in the video while preserving the details.

> AI Noise Reduction Gen2 is designed to distinguish unwanted noise from real detail in low light.

It says the model runs 120 billion operations on every single frame. It says the camera keeps "fine details visible" when "the
room grows dim". It mentions first and second place in a camera ranking, and the footnote says that testing was commissioned.

What it never mentions is movement. Not motion, not ghosting, not once, in a post about a camera for video calls. You move on
video calls.

## 1. Surface's AI denoiser

`SurfaceEnhancedDenoiser.dll`. It comes on when it's dark, the one time you need help, and it's terrible.

Wave your hand in a dim room and the fingers you had a moment ago stay there for several frames. It can't tell your hand from
noise, so it keeps the old one and draws the new one as well. Skin goes waxy in some places and crunchy in others.

Now turn it off and change nothing else. The ghost fingers go, and the picture gets **better**. In our test clip there wasn't
even more noise without it. So that's 120 billion operations a frame, about two trillion a second at the 17 frames this camera
manages in the dark, to end up worse than doing nothing.

That isn't a tuning problem. A noise filter that loses to being switched off should not have shipped, and anyone who had
waved a hand in front of it in a dark room would have known.

## 2. Qualcomm's motion filter (MCTF)

This is the one that rips chunks out of your video. MCTF is motion compensated temporal filtering: it cuts the picture into
pieces, guesses where each piece moved, drags the matching piece over from old frames and blends it in.

In the dark, with a hand moving, it guesses wrong. Constantly. You get slabs of an old palm stuck onto a new one, and your face
showing through your fingers. That is not video of your hand. It's a collage of where your hand used to be, sold as a
live picture.

To be fair to AI, this part isn't AI. It's an old technique, and its weakness is just as old: when you can't track the
motion, don't blend. This one blends anyway. That's lazy.

Worse, it keeps running when the AI part is off, so if you find the first culprit and kill it, the picture is still
smeared and you think you got it wrong. We did.

| In the dark | Fingers while moving | Face behind the hand |
|---|---|---|
| stock | ghost fingers for several frames | mixed into the hand |
| AI off | see-through, smeared | bleeds through the hand |
| AI off, MCTF off | separate, clean edges | stays behind it |
| both off, HDR off | the same, about half the flicker | stays behind it |

HDR isn't guilty of the smearing. It just adds flicker in the dark.

## About that "1080p"

Microsoft's [spec sheet](https://learn.microsoft.com/en-us/surface/tech-specs/surface-laptop-138inch-15inch-8thedition-snapdragon)
says "1080p Full HD camera". It doesn't say that on this unit the sensor behind it is 2 megapixels. That is what 1080p comes to, so
the number isn't false. But it means there isn't one pixel to spare, and then the software takes what little detail there is and
smears it. The file is still 1920x1080. What's in it isn't, not when you move in the dark.

Some units of the same laptop have a 12 megapixel camera instead. The spec sheet doesn't mention that either.

## The switches exist. Nobody tells you

The driver reads these DWORDs from `HKLM\SYSTEM\CurrentControlSet\Control\Qualcomm\Camera` when the camera device
restarts. The key doesn't exist by default and we found no Windows documentation for it.

| Value | What it does |
|---|---|
| `DisableSurfaceDenoiser` = 1 | turns off the AI denoiser |
| `EnableMCTF` = 0 | turns off the patch dragging |
| `EnableEva` = 0 | supposed to turn off motion tracking. Crashed our test program. Leave it |

So the fix was already in the driver, as an off switch. Both companies had it. It isn't in Settings, and we found nothing that
tells owners it exists. Qualcomm does document the MCTF switch, for its Linux developer boards. If you paid S$2,500 for the laptop, you get to
find it with a disassembler.

## The official switch is half a switch

Windows does have a documented control for turning off temporal denoising, and the driver accepts it. But:

- It resets every time an app closes the camera. There's no switch anywhere in Settings.
- You can save it as a default through `IMFCameraConfigurationManager`. That works.
- Doing the same for HDR returns success and does nothing. No error, just ignored.
- Set after the stream has started it's a mild version (flicker 0.8, stock is 0.6). Set before, it's far grainier (4.7).
  Same control, same value, and nothing mentions that the order matters.
- Dark smearing was still there with it on.

This patcher uses none of that. It throws out the lot and starts from raw.

Two of the biggest companies in the world made this. The same laptop, with the same sensor, gives a clean picture as soon as their
software is out of the way.
