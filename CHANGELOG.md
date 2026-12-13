# Changelog

Изменения PureC libc (libpurec, libm, crt0, ld-purec.so.1). Новые версии и записи сверху. Релиз `vX.Y.Z` создаётся сам, когда PR вливается в `main` и в `VERSION` стоит ещё не выпущенная версия. До v2.2.0 libc жила внутри PureC OS, её история есть в git и в [changelog PureC OS](https://github.com/PureC-OS/PureC-OS/tree/main/CHANGELOG).

## v2.2.0

### Отдельный репозиторий (2026-12-13)

- libc вынесена из PureC-OS-Core-Programs в этот репозиторий вместе с историей: 183 коммита из `src/libc` главного репо и 40 из `libc/` Core-Programs, файлы лежат в корне. В Core-Programs на том же пути `libc/` теперь сабмодуль.
- Версия лежит в файле `VERSION`. Из неё берутся имя `libpurec.so.X.Y.Z` и SONAME `libpurec.so.X`, а PureC OS читает её оттуда же (`mk/toolchain.mk`, `mk/pkg/ports.py`).
- Самодостаточный `Makefile`, главный репозиторий не нужен. `make` собирает в `build/lib`: `libpurec.a`, `libpurec.so`, `libm.a`, `libm.so.6`, `crt0.o`, `crt0-pic.o`, `pc-ld.o`, `ld-purec.so.1` и пустые `libpthread.a`, `libdl.a`, `librt.a`, `libutil.a`. Переменные `BIN_DIR` и `CROSS` можно задать снаружи, так собирает PureC OS (`mk/toolchain.mk` экспортирует их).
- Если `x86_64-elf-gcc` нет, сборка идёт системным gcc. Ему выключаются PIE, stack-clash protection, CET и `_FORTIFY_SOURCE`, а заголовки хоста отрезаются (`-nostdinc`, только заголовки компилятора и свои). Экспортируемые и внешние символы `libpurec.so`, `libm.so.6` и `ld-purec.so.1` совпадают с кросс-сборкой.
- CI (`.github/workflows/tests.yml`) запускается только при влитии PR в `dev` или `main` и вручную. Цепочка: тесты, затем сборка, затем релиз (только для `main`). Новый прогон отменяет старый, у задач есть таймауты, Cancel работает (`!cancelled()` вместо `always()`).

### libm отдельно от libc, новые exp и exp2 (2026-12-13)

- Математика вынесена из `libpurec` в отдельную библиотеку, как в glibc: `libm.a` и `libm.so.6` (SONAME `libm.so.6`, зависит от `libpurec.so.2`). Исходники в `libm/`. В `libpurec.a` и `libpurec.so` больше нет ни одного математического символа, поэтому программам с математикой нужен `-lm`.
- Ошибки по `math_errhandling = MATH_ERRNO | MATH_ERREXCEPT`: при ошибке ставится `errno` (`EDOM` или `ERANGE`) и поднимается FE-флаг. Общие помощники лежат в `libm/internal.h` и `libm/errors.c`: `pcm_domain`, `pcm_pole`, `pcm_overflow`, `pcm_underflow`, а `pcm_narrowf` ставит errno, когда float переполняется только при сужении из double.
- `exp`, `exp2`, `expf`, `exp2f` написаны заново без x87. Схема Танга: таблица 2^(j/128) с поправочными хвостами (её генерирует `libm/gen/gen_exp.py` на mpmath с точностью 300 бит) и полином 5-й степени. Субнормальные результаты округляются без двойного округления. Максимальная ошибка на 200 000 точек: exp 0.511 ULP, exp2 0.508 ULP (было 0.724 и 0.539 без флагов и errno).
- `ar` теперь пересоздаёт архивы с нуля: раньше старые объекты оставались в `libpurec.a` после удаления из списка.

### Тесты (2026-12-13)

- `tests/`: свой мини-харнесс без зависимостей, `make test` или `make -C tests test`. Нужны gcc и MPFR (`libmpfr-dev`).
- Объекты libm собираются хостовым gcc и через `objcopy --redefine-syms` переименовываются в `pc_*`, чтобы не путаться с glibc. Отсутствующая функция видна как `missing`, а не как ошибка линковки.
- `tests/math/edge.c`: граничные случаи по C11 Annex F (±0, ±inf, NaN, субнормали, переполнение и антипереполнение, все спецслучаи `pow`, `atan2`, `fmod`, `remainder`), проверка FE-флагов и `errno`, отдельные проверки `modf`, `frexp`, `ldexp`, `ilogb`, `logb`, `lrint`, `lround`, `remquo`, `nextafter`, `fma`, `nan()`.
- `tests/math/ulp.c`: ошибка в ULP против MPFR (256 бит) для double, float и long double. Случайные точки (половина из «интересного» диапазона функции, половина — случайные биты) плюс трудные входы: `1e22`, кратные π/2, пороги exp, субнормали. Число точек задаёт `MATH_N`.
- Функции, эталоны, диапазоны и допуски описаны одной строкой в `tests/math/funcs.def`.
- Что показал первый прогон старой libm: `sin`, `cos`, `tan` неверны на больших аргументах (нет редукции Пэйна–Ханека); `erfl`, `erfcl`, `tgammal`, `powl` ошибаются на 8–70 ULP; не ставились errno и FE-флаги; `frexp` и `ldexp` ошибались на 1 бит на `0x1p-1074`; `modf(±inf)` возвращал inf вместо ±0; `modf(-3)` и `erf(-0)` теряли знак нуля; `nan("0x123")` терял payload. Всё это чинится по мере переписывания.
