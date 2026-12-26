# Known-answer test for the denoiser. A bright "hand" sweeps over a flat dark wall, with noise like this sensor's.
# Once the hand has moved on, the wall behind it must look like wall again, straight away. Needs only numpy.
#   python tests/ghost.py build\SurfaceCameraPatcher.exe [setting value ...]
import pathlib, subprocess, sys, tempfile
import numpy as np
W, H, N = 1920, 1080, 26
exe = str(pathlib.Path(sys.argv[1]).resolve()); extra = sys.argv[2:] or ["cpu", "1"]
rng = np.random.default_rng(1)

def pack(v):   # 10-bit packed: four high bytes, then one byte with the low two bits of each
    q = v.reshape(H, W // 4, 4); b = np.zeros((H, W // 4, 5), np.uint8); b[..., :4] = q >> 2
    b[..., 4] = (q[..., 0] & 3) | (q[..., 1] & 3) << 2 | (q[..., 2] & 3) << 4 | (q[..., 3] & 3) << 6
    return b.tobytes()

left = lambda i: 200 + 60 * i
with tempfile.TemporaryDirectory() as t:
    src, dst = pathlib.Path(t, "in"), pathlib.Path(t, "out"); src.mkdir()
    for i in range(N):
        light = np.full((H, W), 12.0); light[400:700, left(i):left(i) + 240] = 40
        (src / f"{i:03}.raw").write_bytes(pack(np.clip(np.round(rng.poisson(light / 1.1) * 1.1 + rng.normal(0, 2.7, light.shape) + 64), 0, 1023).astype(np.uint16)))
    r = subprocess.run([exe, "/files", str(src), str(dst), *extra], timeout=100)
    if r.returncode: sys.exit(f"FAIL: the app returned {r.returncode}")
    y = [np.fromfile(dst / f"{i:03}.nv12", np.uint8)[: W * H].reshape(H, W).astype(float) for i in range(N)]
    print((dst / "time.txt").read_text().strip())
bad = []
def check(name, value, ok): print(f"{'ok  ' if ok else 'FAIL'} {name}: {value:.2f}"); bad.extend([] if ok else [name])
o = y[-1]; wall = o[800:1000, 200:1700]; hand = o[440:660, left(N - 1) + 40:left(N - 1) + 200]; step = hand.mean() - wall.mean()
check("hand is brighter than the wall", step, step > 15)
for back in (1, 2, 4):   # the strip the hand left this many frames ago
    x = left(N - 1 - back); s = 100 * (o[440:660, x + 8:x + 52].mean() - wall.mean()) / step
    check(f"hand left behind after {back} frame(s), %", s, abs(s) < 10)
# the test must be able to see a ghost: averaging the last four frames blindly has to fail it
m = np.mean(y[-4:], 0); x = left(N - 2); g = 100 * (m[440:660, x + 8:x + 52].mean() - m[800:1000, 200:1700].mean()) / step
check("the same for a plain 4-frame average, % (must be bad)", g, g > 15)
one = y[0][800:1000, 200:1700].std(); check("grain on the still wall, share of the first frame's", wall.std() / one, wall.std() < .8 * one)
sys.exit("failed: " + ", ".join(bad) if bad else 0)
