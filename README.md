# dp4_io

`dp4_io` is a small C11 library and tool set that models the stereo input and
output stage of an Ensoniq DP/4 style processor. It provides independent stage
objects, complete fixed-rate chains, a per-architecture static library, native
tests, and measurement/benchmark tools.

The DSP model is deliberately fixed-rate:

- host rate: **44100 Hz**
- model/seam rate: **35700 Hz**
- exact ratio: **host:model = 21:17**

It is not a general-purpose resampler and has no runtime rate or mode
configuration beyond the fixed enable masks.

## Signal flow

Input chain (`dp4_io_input`), 44.1 kHz to 35.7 kHz:

1. fixed input line gain, **-9.84 dB**
2. pre-emphasis shelf (`DP4_IO_IN_PREEMPH`)
3. Padé [3/2] soft clip (`DP4_IO_IN_SOFTCLIP`)
4. selected 21:17 decimator (always active; Speex by default, custom optional)
5. CX20018-style 16-bit ADC (`DP4_IO_IN_ADC`)

Output chain (`dp4_io_output`), 35.7 kHz to 44.1 kHz:

1. optional TDA1541A-style 16-bit DAC quantiser at 35.7 kHz (`DP4_IO_OUT_DAC`)
2. selected 17:21 interpolator to 44.1 kHz (always active; Speex by default,
   custom optional)
3. optional de-emphasis at 44.1 kHz (`DP4_IO_OUT_DEEMPH`)
4. fixed output line gain, **+9.84 dB**

`dp4_io_dac` is a model-rate (35.7 kHz in/out) quantiser. The output chain owns
the resampler and uses it for every output path, with or without DAC.

The 21:17 / 17:21 rate converter is selected at build time. The default
`RESAMPLER=speex` backend uses the vendored Speex DSP resampler.
`RESAMPLER=custom` uses an internal 8th-order elliptic low-pass (4 SOS) with
4-point Catmull-Rom interpolation/decimation in both directions. The corner is
placed below the 17.85 kHz model Nyquist for anti-alias/image rejection.

Enable masks are fixed at handle creation and unknown bits are rejected:

```c
#define DP4_IO_IN_PREEMPH   (1u << 0)
#define DP4_IO_IN_SOFTCLIP  (1u << 1)
#define DP4_IO_IN_ADC       (1u << 2)
#define DP4_IO_IN_DEFAULT   (DP4_IO_IN_PREEMPH | DP4_IO_IN_SOFTCLIP | \
                             DP4_IO_IN_ADC)

#define DP4_IO_OUT_DAC      (1u << 0)
#define DP4_IO_OUT_DEEMPH   (1u << 1)
#define DP4_IO_OUT_DEFAULT  (DP4_IO_OUT_DAC | DP4_IO_OUT_DEEMPH)
```

The default masks enable every optional stage.

## Seam contract

`dp4_io_input_process()` produces model-rate frames. `dp4_io_output_process()`
consumes model-rate frames and produces host-rate frames. `dp4_io_dac_process()`
is a same-rate 35.7 kHz stage. The seam is always a finite 35.7 kHz stereo
stream.

The input chain sanitises at its boundary: NaN becomes zero, and finite values
and infinities are clamped to `[-2.0, +2.0]`. The output chain assumes the seam
is already finite and does not sanitise again.

## Public API and processing contract

Headers live in `include/dp4_io/`. All public headers are C++ safe.

Stereo planar buffers are used throughout:

```c
typedef struct { const float *l; const float *r; } dp4_io_stereo_in;
typedef struct { float *l; float *r; size_t cap; } dp4_io_stereo_out;
```

Every process function has the same shape and returns the number of stereo
frames written:

```c
size_t dp4_io_foo_process(dp4_io_foo *obj,
                          const dp4_io_stereo_in *in,
                          dp4_io_stereo_out *out,
                          size_t frames);
```

Rules:

- `frames` counts stereo frames, not individual samples.
- arbitrary block sizes are allowed; state carries across calls.
- `process()` never allocates.
- same-rate stages allow exact in-place operation when
  `out->l == in->l && out->r == in->r`; other aliasing, including channel
  swaps, is rejected.
- rate-changing stages and chains require non-overlapping input and output
  channel buffers (any pointer equality is rejected).
- `out->cap` is checked before any input is consumed. Insufficient capacity
  returns zero and leaves the object unchanged.
- invalid arguments, aliasing, insufficient capacity and `frames == 0` return
  zero.
- `*_max_out()` is conservative for one call.
- `*_reset()` clears DSP state and restores fixed RNG seeds. It never allocates.
- `*_destroy(NULL)` and `*_reset(NULL)` are no-ops.
- handles are independent but not individually thread-safe.

Public objects: `dp4_io_preemphasis`, `dp4_io_softclip`, `dp4_io_resampler`,
`dp4_io_adc`, `dp4_io_dac`, `dp4_io_deemphasis`, `dp4_io_input`,
`dp4_io_output`.

`dp4_io_softclip_create(double threshold)` builds the stateless threshold-based
Padé [3/2] limiter. The threshold must be finite and in `0 .. 0.999`; anything
else returns `NULL`. `dp4_io_input` always creates it with the default
`DP4_IO_SOFTCLIP_DEFAULT_THRESHOLD` (0.98) and has no chain-level threshold
option. `dp4_io_softclip_reset()` is a stateless no-op that preserves the
threshold.

`dp4_io_resampler` supports the two fixed modes
`DP4_IO_RESAMPLE_DECIM_44100_35700` (Q4) and
`DP4_IO_RESAMPLE_INTERP_35700_44100` (Q2). It also exposes backend-appropriate
input and output group delays: Speex latency for the Speex backend, or the
nominal custom pipeline delay for the custom backend.

## Fixed DSP details

Processing state is `float`; coefficients and coefficient computation use
`double`. `DP4_IO_PI` is `3.14159265358979323846`. Builds use
`-ffp-contract=off` and do not use `-ffast-math`.

The fixed line gains reproduce the composite-chain headroom staging of the
modeled path. The pre-emphasis shelf has a +9.98 dB asymptote, so its
worst-case pre-emphasised full-scale tone is +9.393 dB; without trimming it
would exceed the ADC's full-scale input. The input chain therefore applies
`DP4_IO_IN_GAIN_DB = -9.84 dB` before pre-emphasis, and the output chain
restores it with `DP4_IO_OUT_GAIN_DB = +9.84 dB` after de-emphasis, leaving the
model unity gain overall. Both gains are fixed internal constants rather than a
public gain stage, and the input trim applies even when pre-emphasis or soft
clipping are disabled.

The input limiter is a threshold-based Padé [3/2] soft clip. It is exactly
linear below `|x| = T`, follows the `z*(27 + z^2)/(27 + 9*z^2)` knee above
`T` (with `z = (|x| - T)/(1 - T)` clamped to `0 .. 3`), reaches exactly
`+/-1.0` at `|x| = T + 3*(1 - T)`, and is held at `+/-1.0` beyond that. The
default threshold is `T = 0.98`, so the ceiling is 1.04. The curve is
continuous with a continuous first derivative at both the knee and the
ceiling. `dp4_io_input` always uses the default; the standalone constructor
accepts thresholds from 0 to 0.999.

Biquads are transposed direct form II:

```text
y  = b0*x + z1;
z1 = b1*x - a1*y + z2;
z2 = b2*x - a2*y;
```

Emphasis shelves use the hardware corners transcribed in
`schematics/dp4_analog_notes.md`:

- zero: **2740 Hz**
- pole: **8640 Hz**
- pre-emphasis is `(1 + s*tau1) / (1 + s*tau2)`
- de-emphasis swaps numerator and denominator
- both run at **44100 Hz**
- coefficients use bilinear prewarping at the geometric mean of the two
  corners

The ADC model runs at 35.7 kHz. Each sample uses a 16-bit round-half-up
quantiser, a fixed 2nd/3rd-order nonlinearity with `h2 = 7.071e-5` and
`h3 = 1.414e-4` (0.005% THD at 0 dBFS, split evenly between the two
harmonics), and seeded uniform-LCG noise with a full-band sigma of
`2.9839e-5` FS (`-87 dB` in a 20 kHz band at 35.7 kHz). Its L/R LCG seeds
are fixed at `987654321` and `987654322`; there is no droop, integrator or
level tracking.

The DAC model runs at 35.7 kHz as a same-rate 16-bit quantiser with
per-channel seeded mismatch tables. The lower ten bits use passive-divider
weight errors with sigma `0.18*2^((k-9)/2)` LSB; the upper six use DEM
weight errors with sigma `0.04` LSB, and draws are accepted only when the
worst major carry is `0.30-0.90` LSB. Channel 0 uses the fixed reference
table. A static 2nd-order bow of `1.5e-5` adds about `-102.5 dB` of second
harmonic, and uniform-LCG noise gives `-110 dB` in a 20 kHz band. Its L/R
LCG seeds are fixed at `135792468` and `135792469`. There is no glitch or
slew limiter. It is a same-rate quantiser; the selected resampler performs
the 17:21 conversion with no separate reconstruction biquad.

The custom resampler backend runs both directions as stereo state inside each
SOS section and a shared four-sample Catmull-Rom history. Decimation applies a
four-section 8th-order elliptic anti-aliasing filter at the input rate before
fractional decimation; interpolation evaluates Catmull-Rom at the low rate
before a four-section 8th-order elliptic anti-imaging filter at the output
rate. Phase is aligned to the sample grid (primed history, no zero-history
startup transient) with ~2 input-sample nominal latency (IIR phase excluded).
On ARM builds with `DP4_IO_SIMD_NEON`, the custom backend uses two-lane NEON
helpers; other builds use scalar math. Coefficients are designed once in
`*_init`; processing never allocates.

## SIMD

The internal `src/internal/simd2.h` abstraction selects a two-lane stereo
vector path:

- x86: `DP4_IO_SIMD_SSE`, `<xmmintrin.h>`, low two lanes of `__m128`
- ARM: `DP4_IO_SIMD_NEON`, `<arm_neon.h>`, `float32x2_t`
- otherwise: a scalar two-float fallback

Biquad state updates and soft clipping use the abstraction. The limiter's
branch-free sign/linear selection uses `dp4_io_s2_select_gt()` (SSE2
compare/and/andnot/or, NEON `vcgt_f32` + `vbsl_f32`, scalar per-lane ternary).
Branch-heavy ADC and DAC logic stays scalar. ARMv7 NEON uses scalar per-lane
division for the 2-lane divide fallback. `make SIMD=scalar` provides a scalar
reference build. The custom resampler backend has its own stereo SOS/Catmull-
Rom helpers: ARM builds with `DP4_IO_SIMD_NEON` use two-lane NEON helpers, and
other builds (including `make SIMD=scalar`) use scalar math.

Speex is compiled from the vendored `third_party/speexdsp` when the Speex
backend is selected, with:

```text
-DOUTSIDE_SPEEX -DRANDOM_PREFIX=dp4_io_speex
-DFLOATING_POINT -DRESAMPLE_FULL_SINC_TABLE
```

plus `-DUSE_SSE` on x86 and `-DUSE_NEON` on ARM. Scalar builds omit the Speex
SIMD define.

## Build

The library is built as GNU C11 (`-std=gnu11`) per architecture:

```text
build/native/libdp4_io.a
build/arm32/libdp4_io.a
build/arm64/libdp4_io.a
build/native/custom/libdp4_io.a   # RESAMPLER=custom
```

`RESAMPLER=speex` is the default. `RESAMPLER=custom` selects the internal
resampler. Each backend has its own build tree, so switching backends never
reuses stale objects.

Common commands:

```sh
make                 # native library, tests and tools
make lib             # library only
make test            # build and run native tests
make demo            # build build/native/tools/dp4_io_demo
make sweep           # build and run dp4_io_sweep
make bench           # build and run dp4_io_bench
make clean           # remove build/

make SIMD=scalar test
make RESAMPLER=custom test
make RESAMPLER=custom bench
make ARCH=arm32 lib
make ARCH=arm64 lib
make ARCH=arm32 RESAMPLER=custom lib
```

Cross builds are library-only. Default cross prefixes are
`arm-linux-gnueabihf-` and `aarch64-linux-gnu-`; override with
`CROSS_COMPILE=...`. The default compiler flags are:

```text
-std=gnu11 -O2 -Wall -Wextra -ffp-contract=off -DDP4_IO_RESAMPLER_USE_CUSTOM=0
```

`RESAMPLER=custom` replaces the last define with
`-DDP4_IO_RESAMPLER_USE_CUSTOM=1` and omits the Speex object from the library.

## Tools

### `dp4_io_demo`

```sh
build/native/tools/dp4_io_demo [--in-mask N] [--out-mask N]
    [--bits 16|24|32] input.wav output.wav
```

Stereo/mono 44.1 kHz WAV input, processed through `dp4_io_input` and
`dp4_io_output`. Mono input is duplicated. `--bits 16` writes PCM_16, `24`
writes PCM_24, and `32` writes float WAV. The tool prints frame counts and
nominal latency.

### `dp4_io_sweep`

```sh
build/native/tools/dp4_io_sweep [response|thd|all]
    [--dut input|output|chain|adc|dac|all]
    [--fmin 20] [--fmax 20000] [--ppo 12]
    [--level-db -20] [--thd-level-db -1] [--thd-freq 1000]
    [--thd-level-start -60] [--thd-level-stop 0] [--thd-level-step 3]
    [--duration 0.5] [--settle 0.25] [--thd-duration 1.0]
    [--in-mask N] [--out-mask N] [--csv FILE]
```

Frequency response DUTs are `input`, `output`, and `chain`. THD DUTs are the
standalone `adc` and `dac` (the DAC DUT is the model-rate quantiser at
35.7 kHz). Measurements use a common 21:17 grid (`df = 2100/M`),
rectangular-window Goertzel at exact bins, and report THD and THD+N. Response
rows use gain only; THD rows also report the number of harmonics used.

### `dp4_io_bench`

```sh
build/native/tools/dp4_io_bench [--dut name|all] [--block 256]
    [--reps 5000] [--warmup 100] [--signal noise|sine]
    [--level-db -20] [--csv FILE]
```

Benchmarks all stage objects, both resampler directions for the selected
backend, the ADC and model-rate DAC quantiser, and the
input/output/whole chains (DAC and DAC-disabled output variants). Whole-chain
DUTs time the input and output chain calls together.

The console reports per-channel rates so the resampler figures are directly
comparable with single-channel Speex baselines (build with `RESAMPLER=speex`
for Speex figures and `RESAMPLER=custom` for the custom backend):

```text
dut                  in/out     ns/in    ns/out     Msa/s   realtime     min ns  median ns     p99 ns
resampler-decim      256/207     10.10     12.48     98.99     2244.8     5172.0     6564.0    10495.0
resampler-interp     256/316      7.39      5.99    135.24     3788.1     3786.0     4017.0     6947.0
```

- `ns/in`, `ns/out`, `Msa/s` and `realtime` divide the stereo workload by both
  channels.
- The headline throughput figures use the minimum block time; `median ns` and
  `p99 ns` show scheduler spread. Use `--block 1024` for a larger block size.
- `--csv FILE` writes the same per-channel fields plus every block-time
  statistic.

At the default 256-frame block, the resampler figures are in the range of
mono Speex measurements (roughly 10–11 ns per input sample for 21:17
decimation and 8 ns per input sample for 17:21 interpolation). Running one DUT
in isolation can under-report speed until the CPU ramps up; `--dut all` is the
most stable comparison.

## Latency

- Input chain: selected decimator input latency in host frames. Speex reports
  its internal latency; the custom backend reports a nominal 1.0 frame. IIR
  phase is excluded.
- Output chain (DAC and DAC-disabled): selected interpolator output latency in
  host frames. The DAC quantiser is zero-delay; the 17:21 conversion is owned
  by the resampler. Speex reports its internal latency; the custom backend
  reports two input samples, i.e. `2 * 44100 / 35700 ≈ 2.47` output frames.
  IIR phase is excluded.
- Standalone resampler: backend-appropriate input and output latency accessors
  are exposed.

## Circuit basis and vendored dependency

The circuit-analysis basis is `schematics/dp4_analog_notes.md`, transcribed
from the original Ensoniq DP/4+ service schematics (Analog Board 401025101
Rev D; Digital Board 401024201 Rev C).

`third_party/speexdsp/` contains vendored SpeexDSP resampler code
(BSD-3-Clause; see `third_party/speexdsp/COPYING`). The upstream logic is
unmodified; only the integration symbol prefix is set by the build.
