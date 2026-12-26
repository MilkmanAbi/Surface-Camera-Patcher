# Draws the icons from the Lucide camera (assets/lucide-camera.svg), one clean drawing per size. Needs rsvg-convert.
# white.ico and black.ico are plain lines, used by the app to match the taskbar and window colour. app.ico is for the
# places that cannot choose (Explorer, Start): white lines with a thin dark edge, so it shows on both.
import re, struct, subprocess, pathlib
root = pathlib.Path(__file__).resolve().parent.parent
shapes = "".join(re.findall(r"<(?:path|circle)[^>]*/>", (root / "assets/lucide-camera.svg").read_text()))
def png(n, line, edge):
    w = 2 if n > 20 else 2.2; g = lambda c, w, o=1: f'<g fill="none" stroke="{c}" stroke-opacity="{o}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round">{shapes}</g>'
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" width="{n}" height="{n}" viewBox="{".2 .2 23.6 23.6" if edge else "1 1 22 22"}">{g(edge, w + 1.5, .75) if edge else ""}{g(line, w)}</svg>'
    return subprocess.run(["rsvg-convert"], input=svg.encode(), stdout=subprocess.PIPE, check=True).stdout
def ico(name, line, edge=None):
    sizes = [16, 20, 24, 28, 32, 40, 48, 64, 96, 128, 256]; data = [png(n, line, edge) for n in sizes]; out = struct.pack("<HHH", 0, 1, len(sizes)); off = 6 + 16 * len(sizes)
    for n, d in zip(sizes, data): out += struct.pack("<BBBBHHII", n % 256, n % 256, 0, 0, 1, 32, len(d), off); off += len(d)
    (root / "src" / name).write_bytes(out + b"".join(data))
ico("white.ico", "#fff"); ico("black.ico", "#1b1b1b"); ico("app.ico", "#fff", "#1b1b1b")
