// Everything the user can adjust. One table drives the sliders, saving, presets and the defaults.
#pragma once
enum { DN_FULL, DN_AVERAGE, DN_SMOOTH, DN_OFF, DN_SURFACE, DN_COUNT };
// The values here are the defaults. "Reset to defaults" and the Natural preset both use them.
struct Settings {
    float bright = 1, boost = 12, contrast = .25f, sat = 1, sharp = .4f, warm = 0, tint = 0;                        // picture
    float frames = 24, motion = 1, detail = 1, colour = 1, fade = 1.5f, speck = .6f, grain = .2f;                 // noise
    int denoiser = DN_FULL, cpu = 0, autoWb = 1, flip = 0;
};
struct Slider { const wchar_t *key, *name, *hint; float Settings::*v; float lo, hi; const wchar_t* fmt; float show; int page; };
static const Slider kSliders[] = {
    {L"bright", L"Brightness", L"How bright the picture is compared with the automatic level", &Settings::bright, .4f, 2.5f, L"%.0f%%", 100, 0},
    {L"boost", L"Boost in the dark", L"The most a dark room may be brightened. High values show more noise", &Settings::boost, 1, 30, L"%.0f\u00d7", 1, 0},
    {L"contrast", L"Contrast", L"Deeper shadows and brighter highlights", &Settings::contrast, 0, 1, L"%.0f%%", 100, 0},
    {L"sat", L"Colour strength", L"0% is black and white", &Settings::sat, 0, 2, L"%.0f%%", 100, 0},
    {L"sharp", L"Sharpness", L"Brings back fine detail the lens loses. Leaves dark, noisy parts alone", &Settings::sharp, 0, 1, L"%.0f%%", 100, 0},
    {L"warm", L"Warmth", L"Left is cooler, right is warmer", &Settings::warm, -1, 1, L"%+.0f", 100, 0},
    {L"tint", L"Tint", L"Left is greener, right is pinker", &Settings::tint, -1, 1, L"%+.0f", 100, 0},
    {L"frames", L"Frames averaged", L"Still parts of the picture are averaged over this many frames", &Settings::frames, 1, 64, L"%.0f", 1, 1},
    {L"motion", L"Motion sensitivity", L"Higher reacts to smaller movements, so less ghosting but more noise", &Settings::motion, .3f, 3, L"%.0f%%", 100, 1},
    {L"detail", L"Detail smoothing", L"Smooths grain inside each frame. High values soften fine detail", &Settings::detail, 0, 5, L"%.0f%%", 100, 1},
    {L"colour", L"Colour smoothing", L"Removes blotches of colour", &Settings::colour, 0, 5, L"%.0f%%", 100, 1},
    {L"fade", L"Fade colour in the dark", L"Turns to grey where there is too little light to tell the colour", &Settings::fade, 0, 6, L"%.0f%%", 100 / 1.5f, 1},
    {L"speck", L"Dark speck removal", L"Removes black dots after something dark has moved", &Settings::speck, 0, 3, L"%.0f%%", 100 / .6f, 1},
    {L"grain", L"Natural grain", L"Leaves some real grain so smooth areas do not look like plastic", &Settings::grain, 0, 1, L"%.0f%%", 100, 1},
};
static const int kSliderCount = sizeof kSliders / sizeof *kSliders;
// Back to the defaults, but keep what is about the laptop and not the look: mirror, and graphics chip or processor.
inline Settings Defaults(const Settings& now) { Settings s; s.cpu = now.cpu; s.flip = now.flip; return s; }
inline bool IsDefault(const Settings& s) { Settings d; bool eq = s.denoiser == d.denoiser && s.autoWb == d.autoWb; for (auto& q : kSliders) eq &= s.*q.v == d.*q.v; return eq; }
inline Settings Preset(int i) {
    Settings s;
    if (i == 1) { s.frames = 40; s.sharp = .25f; s.detail = 2.2f; s.colour = 2.5f; s.grain = 0; s.speck = 1; }                    // Smooth
    if (i == 2) { s.detail = .45f; s.grain = .35f; s.sharp = .65f; s.motion = 1.3f; }                              // Detailed
    if (i == 3) { s.sharp = .2f; s.frames = 6; s.detail = .1f; s.colour = 1; s.grain = .8f; s.fade = 1; s.motion = 1.6f; }       // Film grain
    return s;
}
