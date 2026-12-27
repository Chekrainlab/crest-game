# Насколько звук «в ящике»: повторы через 15–60 мс (эхо-гребёнка), громкость, состав. python Tests/robot.py a.wav [b.wav]
import sys, wave, math, cmath
from array import array
def fft(x):
    n = len(x)
    if n == 1: return x
    e, o = fft(x[0::2]), fft(x[1::2]); t = [cmath.exp(-2j * math.pi * k / n) * o[k] for k in range(n // 2)]
    return [e[k] + t[k] for k in range(n // 2)] + [e[k] - t[k] for k in range(n // 2)]
N = 16384
for name in sys.argv[1:]:
    w = wave.open(name); a = array('h', w.readframes(w.getnframes())); L = a[0::2]
    P = [0.0] * N; used = 0
    for s in range(8, min(36, len(L) // 48000 - 1), 2):
        F = fft([L[s * 48000 + i] / 32768 * (0.5 - 0.5 * math.cos(2 * math.pi * i / N)) for i in range(N)]); used += 1
        for i in range(N): P[i] += abs(F[i]) ** 2
    # отбеливание плавной огибающей, затем автокорреляция: остаются только повторы
    half = P[:N // 2]; cum = [0.0]
    for v in half: cum.append(cum[-1] + v)
    flat = [0.0] * N
    for i in range(40, N // 2):
        r = max(20, i // 12); lo, hi = max(0, i - r), min(N // 2, i + r); flat[i] = flat[N - i] = half[i] / ((cum[hi] - cum[lo]) / (hi - lo) + 1e-15)
    A = [abs(v) for v in fft(flat)]
    rms = [math.sqrt(sum(v * v for v in a[s * 9600:(s + 1) * 9600]) / 9600) / 32768 for s in range(40, len(a) // 9600)]
    db = lambda v: 20 * math.log10(v + 1e-9); rms.sort()
    tot = sum(half); b = lambda lo, hi: 10 * math.log10(sum(half[int(lo * N / 48000):int(hi * N / 48000)]) / tot + 1e-12)
    print(f'{name[-40:]}: эхо-гребёнка {max(A[720:2880]) / A[0] * 100:.1f}% | обычно {db(rms[len(rms) // 2]):.1f} дБ, громкое {db(rms[len(rms) * 95 // 100]):.1f} дБ | <120 {b(20,120):.0f} 120-500 {b(120,500):.0f} 500-2k {b(500,2000):.0f} 2-6k {b(2000,6000):.0f} >6k {b(6000,20000):.0f}')
