# Громкость и состав записи по секундам: python Tests/sound.py ride.wav
import sys, wave, cmath, math
from array import array
w = wave.open(sys.argv[1]); a = array('h', w.readframes(w.getnframes())); L, R = a[0::2], a[1::2]
N = 16384
def fft(x):
    n = len(x)
    if n == 1: return x
    e, o = fft(x[0::2]), fft(x[1::2])
    t = [cmath.exp(-2j * math.pi * k / n) * o[k] for k in range(n // 2)]
    return [e[k] + t[k] for k in range(n // 2)] + [e[k] - t[k] for k in range(n // 2)]
db = lambda v: 10 * math.log10(v + 1e-12)
power = lambda p: sum(v * v for v in p) / len(p) / 32768 ** 2
hann = [0.5 - 0.5 * math.cos(2 * math.pi * i / N) for i in range(N)]
bands = [(20, 120), (120, 500), (500, 2000), (2000, 6000), (6000, 20000)]
print('сек    дБ  Л-П |', '  '.join(f'{a}-{b}' for a, b in bands))
for s in range(len(L) // 48000):
    l, r = L[s * 48000:(s + 1) * 48000], R[s * 48000:(s + 1) * 48000]
    F = [abs(v) ** 2 * 2 / (N * N * 0.375) for v in fft([(l[i] + r[i]) / 65536 * hann[i] for i in range(N)])]
    print(f'{s:3d} {db((power(l) + power(r)) / 2):6.1f} {db(power(l)) - db(power(r)):4.1f} |', '  '.join(f'{db(sum(F[int(a * N / 48000):int(b * N / 48000)])):6.1f}' for a, b in bands))
