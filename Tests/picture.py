# Спектрограммы записей друг под другом: python Tests/picture.py вых.png а.wav б.wav …
import sys, wave, math, cmath
from array import array
from PIL import Image
def fft(x):
    n = len(x)
    if n == 1: return x
    e, o = fft(x[0::2]), fft(x[1::2]); t = [TW[n][k] * o[k] for k in range(n // 2)]
    return [e[k] + t[k] for k in range(n // 2)] + [e[k] - t[k] for k in range(n // 2)]
N, W, H = 2048, 640, 200
TW = {2 ** i: [cmath.exp(-2j * math.pi * k / 2 ** i) for k in range(2 ** i // 2)] for i in range(1, 12)}
hann = [0.5 - 0.5 * math.cos(2 * math.pi * i / N) for i in range(N)]
out = Image.new('RGB', (W, (H + 6) * len(sys.argv[2:])))
for r, name in enumerate(sys.argv[2:]):
    w = wave.open(name); a = array('h', w.readframes(w.getnframes()))[0::2]
    for x in range(W):
        s = int(x * (len(a) - N) / W); F = fft([a[s + i] / 32768 * hann[i] for i in range(N)])
        for y in range(H):
            hz = 40 * (16000 / 40) ** (1 - y / H); k = hz * N / 48000; k0 = max(1, int(k * 0.97)); k1 = max(k0 + 1, int(k * 1.03))
            v = 10 * math.log10(max(abs(F[i]) ** 2 for i in range(k0, k1)) + 1e-9); q = max(0, min(1, (v + 45) / 65))
            out.putpixel((x, r * (H + 6) + y), (int(255 * min(1, q * 1.8)), int(255 * max(0, q * 1.7 - 0.6)), int(255 * (0.25 * (1 - q) + max(0, q * 3 - 2)))))
out.save(sys.argv[1])
