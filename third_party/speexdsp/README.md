# SpeexDSP resampler (vendored)

Only the resampler from [SpeexDSP](https://github.com/xiph/speexdsp) is
vendored here. It is used by `src/resample/resampler.c` for the fixed DP/4
44100 <-> 35700 (21:17) pair, in the float32 path at quality 4 when
decimating and quality 2 when interpolating.

- Upstream project: SpeexDSP (Xiph.Org)
- Core files: tag `SpeexDSP-1.2.1`,
  commit `1b28a0f61bc31162979e1f26f3981fc3637095c8` (2022-06-13)
- SIMD headers: commit `7a15878` (HEAD at vendoring time; 1.2.1 plus the
  missing `<stdint.h>` include in `resample_neon.h`)
- Licence: BSD-3-Clause, see `COPYING`

## Files

Copied unmodified from the upstream tree:

| Upstream path                     | Local path              |
|-----------------------------------|-------------------------|
| `include/speex/speex_resampler.h` | `speex_resampler.h`     |
| `libspeexdsp/resample.c`          | `resample.c`            |
| `libspeexdsp/arch.h`              | `arch.h`                |
| `libspeexdsp/resample_sse.h`      | `resample_sse.h`        |
| `libspeexdsp/resample_neon.h`     | `resample_neon.h`       |
| `COPYING`                         | `COPYING`               |

`resample_sse.h` is identical at 1.2.1 and `7a15878`. `resample_neon.h` is
the `7a15878` version because the 1.2.1 tag omits the `<stdint.h>` include
needed by the AArch64 assembly branch.

Do not patch the upstream logic. The only local integration is in
`src/resample/resampler.c` and the Makefile.

## Compile defines

`resample.c` is built with:

```
-DOUTSIDE_SPEEX -DRANDOM_PREFIX=dp4_io_speex -DFLOATING_POINT \
-DRESAMPLE_FULL_SINC_TABLE
```

- `FLOATING_POINT` selects the float32 kernel (not fixed point).
- `OUTSIDE_SPEEX` switches the header to its stand-alone mode, which avoids
  needing `speexdsp_types.h` and renames the public symbols through
  `RANDOM_PREFIX`.
- `RANDOM_PREFIX=dp4_io_speex` makes the exported symbols
  `dp4_io_speex_resampler_*` so they cannot clash with a system SpeexDSP.
- `RESAMPLE_FULL_SINC_TABLE` forces the direct sinc table. At the fixed
  21:17 ratio and Q4/Q2 the automatic heuristic would otherwise select the
  interpolating kernel; the direct kernel makes one `inner_product_single()`
  call per output and is fully covered by the SSE/NEON headers.

The SIMD headers are selected per target by the Makefile:

```
x86 / x86_64       -DUSE_SSE
AArch64            -DUSE_NEON
ARMv7 NEON         -DUSE_NEON -march=armv7-a -mfpu=neon-vfpv4
```

`USE_SSE` and `USE_NEON` must not be mixed: the headers have no architecture
guard of their own. Use `make SIMD=scalar` for a scalar build.
The float ABI (`-mfloat-abi=hard` for a gnueabihf A17 toolchain) belongs in
the global build flags; the Speex-only flags do not change it.

The bare `asm` keyword in `resample_neon.h` is not valid in strict C11, so
the project builds as `-std=gnu11`.

`resample.c` is compiled into the static library with the project's usual
warning flags; the upstream logic is left unmodified.
