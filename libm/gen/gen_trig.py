#!/usr/bin/env python3
# Генератор констант для sin/cos/tan.
# - twoopi: биты 2/pi словами по 64, впереди два нулевых слова (128 бит
#   отступа), чтобы окно Пэйна-Ханека не уходило в минус ни для какого x.
# - pio2_1, pio2_2: по 33 значащих бита (n*pio2_k точно при n < 2^20),
#   pio2_3 + pio2_3lo — остаток. Для редукции Коди-Уэйта.
# - pio2_hi + pio2_lo: pi/2 парой double, для Пэйна-Ханека.
# - pi_hi + pi_lo, atan_tab[j] = atan(j/64) парой (hi, lo), j = 0..64.
# Запуск: python3 gen/gen_trig.py > trig_data.c
import mpmath as mp

mp.mp.prec = 2000
WORDS = 24


def hexd(v):
    return float(v).hex()


def round_bits(v, bits):
    e = int(mp.floor(mp.log(abs(v), 2)))
    q = mp.mpf(2) ** (e - bits + 1)
    return mp.nint(v / q) * q


pio2 = mp.pi / 2
p1 = round_bits(pio2, 33)
p2 = round_bits(pio2 - p1, 33)
p3 = mp.mpf(float(pio2 - p1 - p2))
p3lo = pio2 - p1 - p2 - p3
hi = mp.mpf(float(pio2))

f = 2 / mp.pi
words = [0, 0]
for _ in range(WORDS - 2):
    f *= 2**64
    w = int(mp.floor(f))
    words.append(w)
    f -= w

print("// СГЕНЕРИРОВАНО gen/gen_trig.py, руками не править.")
print('#include "trig_data.h"')
print()
print("const struct pcm_trig_data pcm_trig_data = {")
print(f"    .invpio2 = {hexd(2 / mp.pi)},")
print(f"    .pio2_1 = {hexd(p1)},")
print(f"    .pio2_2 = {hexd(p2)},")
print(f"    .pio2_3 = {hexd(p3)},")
print(f"    .pio2_3lo = {hexd(p3lo)},")
print(f"    .pio2_hi = {hexd(hi)},")
print(f"    .pio2_lo = {hexd(pio2 - hi)},")
pih = mp.mpf(float(mp.pi))
print(f"    .pi_hi = {hexd(pih)},")
print(f"    .pi_lo = {hexd(mp.pi - pih)},")
print("    .atan_tab = {")
for j in range(65):
    a = mp.atan(mp.mpf(j) / 64)
    ah = mp.mpf(float(a))
    print(f"        {{ {hexd(ah)}, {hexd(a - ah)} }},")
print("    },")
print("    .twoopi = {")
for i in range(0, WORDS, 2):
    print(f"        0x{words[i]:016x}ull, 0x{words[i + 1]:016x}ull,")
print("    },")
print("};")
