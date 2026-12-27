# Строй музыки: каждая громкая частота должна попадать в ноту ре мажора. python Tests/notes.py music.wav
import sys, wave, math
from array import array
sys.path.insert(0, sys.path[0])
w = wave.open(sys.argv[1]); a = array('h', w.readframes(w.getnframes())); m = [(a[i] + a[i + 1]) / 2 for i in range(0, len(a), 2)]
import cmath
def fft(x):
    n = len(x)
    if n == 1: return x
    e, o = fft(x[0::2]), fft(x[1::2])
    t = [cmath.exp(-2j * math.pi * k / n) * o[k] for k in range(n // 2)]
    return [e[k] + t[k] for k in range(n // 2)] + [e[k] - t[k] for k in range(n // 2)]
D, N = 8, 16384 # до 3 кГц, шаг 0,37 Гц
names = 'C C# D D# E F F# G G# A A# B'.split(); good = {'D', 'E', 'F#', 'G', 'A', 'B', 'C#'}
total = bad = 0; worst = 0
for s in range(0, len(m) - N * D, 48000 * 8):
    x = [sum(m[s + i * D:s + i * D + D]) / D * (0.5 - 0.5 * math.cos(2 * math.pi * i / N)) for i in range(N)]
    F = [abs(v) for v in fft(x)[:N // 2]]; top = max(F); found = []
    for k in range(200, 3500):
        if F[k] > top * 0.06 and F[k] == max(F[k - 4:k + 5]):
            f = k * 48000 / D / N; n = 69 + 12 * math.log2(f / 440); c = (n - round(n)) * 100; name = names[round(n) % 12]
            total += 1; worst = max(worst, abs(c))
            if name not in good or abs(c) > 20: bad += 1; found.append(f'!{name}{c:+.0f}')
            else: found.append(name + str(round(n) // 12 - 1))
    print(f'{s // 48000:3d} с:', ' '.join(found))
print(f'нот {total}, мимо строя {bad}, наибольшее отклонение {worst:.0f} сотых полутона')
