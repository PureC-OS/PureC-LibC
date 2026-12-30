#!/usr/bin/env python3
# Генератор таблицы для log/log2/log10/log1p.
# x = 2^k * m, m в [OFF, 2*OFF) ~ [0.709, 1.418), 128 корзин по битам,
# корзина с 1.0 стоит ровно по центру (там invc = 1, logc = 0, и около
# единицы всё считается без потерь). Для корзины j: invc = 1/центр
# (ближайший double), logc = -log(invc) ТОЧНО для этого invc, разбит на
# hi (кратно 2^-42, чтобы k*ln2hi + logc_hi складывались без округления)
# и lo. Запуск: python3 gen/gen_log.py > log_data.c
import struct
import mpmath as mp

mp.mp.prec = 300
N = 128
OFF = 0x3fe6b00000000000


def f64(bits):
    return struct.unpack("<d", struct.pack("<Q", bits))[0]


def hexd(v):
    return float(v).hex()


def hi42(v):
    return mp.mpf(mp.nint(v * 2**42)) / 2**42


ln2 = mp.log(2)
ln2hi = hi42(ln2)
print("// СГЕНЕРИРОВАНО gen/gen_log.py, руками не править.")
print('#include "log_data.h"')
print()
print("const struct pcm_log_data pcm_log_data = {")
print(f"    .ln2hi = {hexd(ln2hi)},")
print(f"    .ln2lo = {hexd(ln2 - ln2hi)},")
for name, c in (("invln2", 1 / ln2), ("invln10", 1 / mp.log(10))):
    h = float(c)
    print(f"    .{name}hi = {hexd(h)},")
    print(f"    .{name}lo = {hexd(c - mp.mpf(h))},")
print("    .tab = {")
for j in range(N):
    center = f64(OFF + j * 2**45 + 2**44)
    invc = float(1 / mp.mpf(center))
    logc = -mp.log(mp.mpf(invc))
    h = hi42(logc)
    print(f"        {{ {hexd(invc)}, {hexd(h)}, {hexd(logc - h)} }},")
print("    },")
print("};")
