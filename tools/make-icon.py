# Draws src/app.ico from the Lucide camera (assets/lucide-camera.svg), one clean drawing per size. Needs rsvg-convert.
import re, struct, subprocess, pathlib
root = pathlib.Path(__file__).resolve().parent.parent
shapes = "".join(re.findall(r"<(?:path|circle)[^>]*/>", (root / "assets/lucide-camera.svg").read_text()))
def png(n):
    small = n <= 32; g = n * (.84 if small else .66); o = (n - g) / 2; w = 2.3 if n <= 24 else 2.1 if small else 1.75
    svg = f'''<svg xmlns="http://www.w3.org/2000/svg" width="{n}" height="{n}"><defs><linearGradient id="a" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#3b8cf5"/><stop offset="1" stop-color="#1b56c9"/></linearGradient></defs>
<rect width="{n}" height="{n}" rx="{n*.22}" fill="url(#a)"/><g transform="translate({o} {o}) scale({g/24})" fill="none" stroke="#fff" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round">{shapes}</g></svg>'''
    return subprocess.run(["rsvg-convert"], input=svg.encode(), stdout=subprocess.PIPE, check=True).stdout
sizes = [16, 20, 24, 28, 32, 40, 48, 64, 96, 128, 256]; data = [png(n) for n in sizes]
out = struct.pack("<HHH", 0, 1, len(sizes)); off = 6 + 16 * len(sizes)
for n, d in zip(sizes, data): out += struct.pack("<BBBBHHII", n % 256, n % 256, 0, 0, 1, 32, len(d), off); off += len(d)
(root / "src/app.ico").write_bytes(out + b"".join(data)); (root / "assets/icon.png").write_bytes(png(1024))
