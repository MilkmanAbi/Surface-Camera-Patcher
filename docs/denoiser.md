# How our denoiser works

Rule one: never guess where things moved. That's what wrecked the stock picture.

In a dark room a typical pixel catches roughly one electron of light per frame (our estimate), so one frame can't look
clean. You have to combine frames. The trick is knowing when not to.

1. **Is it the same thing?** For every pixel, compare the new frame with the average so far. How noisy this sensor is at
   each brightness is known, so the question is whether the difference is bigger than noise. If it is, something moved.
2. **Still:** average it in, up to 24 frames.
3. **Moved:** drop the old picture and start again from the current frame. No patches fetched from elsewhere.
4. **Smooth inside the frame** where there are few frames to work with, stopping at edges. Colour is smoothed more than detail.
5. **Too dark to know the colour:** fade towards grey rather than invent blotches.
6. **Brightness** follows the stock camera's level. A dark room should look like a dark room.

So something that has just moved is grainier for a moment. That's honest noise, and better than a fake hand.

Other things worth knowing:

- A lamp that's too bright for the sensor turned pink after colour correction. Clip all channels at the sensor's white
  *before* the colour matrix.
- Plain sharpening brings out the sensor's checker pattern. Ours works on a band of detail and backs off where it's noisy.
- It's about 20 ms a frame on the graphics chip and about 26 ms on the processor.

`src/shaders.hlsl` is the graphics version, `src/cpu.inc` the processor one. `tests/ghost.py` sweeps a fake hand over a noisy
wall and fails if any of it stays behind.
