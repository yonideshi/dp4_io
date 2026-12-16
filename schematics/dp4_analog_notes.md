# DP/4+ analog path: circuit analysis and model basis

## Source documents and scope

This note is based on the original Ensoniq DP/4+ service schematics:

- **Analog Board, 401025101 Rev D** — line-level input/output circuitry,
  emphasis networks, converters, and sample-and-hold stages.
- **Digital Board, 401024201 Rev C** — the digital converter/rate path.

The Philips **TDA1541A** and **CX20018** datasheets are used only as component
references where a converter's published architecture or pin function helps
read the schematic. They are not a substitute for the board values.

Scope is one fixed line-in -> converter -> line-out path per channel. Switchable
gain and routing variants shown in the Analog Board document are outside this
scope, as are driver/jack stages after the output de-emphasis node. All signal
levels quoted from the drawings are schematic references, not calibrated
measurements.

## Real circuit and parameters

### Input pre-emphasis (Analog Board 401025101 Rev D, input section)

The input shelf is an inverting NJM4565 stage switched through a 74HC4053:

| Part    | Value   | Role                                  |
|---------|---------|---------------------------------------|
| R_in    | 84.5 kΩ | series input (base) resistance        |
| R_fb    | 84.5 kΩ | feedback resistance                   |
| R_boost | 39.2 kΩ | parallel branch in series with C      |
| C       | 470 pF  | shelf capacitor                       |
| C_cpl   | 1 µF    | input coupling into the 84.5 kΩ bias  |

Ignoring inverting polarity, the idealized transfer is

```text
H_pre(s) = (R_fb/R_in) * (1 + s*C*(R_in + R_boost)) / (1 + s*C*R_boost)
```

With the drawn values this gives:

- zero `f_z = 1/(2*pi*C*(R_in + R_boost))` = **2.74 kHz**
- pole `f_p = 1/(2*pi*C*R_boost)` = **8.64 kHz**
- DC gain `R_fb/R_in` = **0 dB**
- HF gain `(R_fb/R_in)*(f_p/f_z)` = **+9.98 dB**
- coupling corner `1/(2*pi*1uF*84.5k)` ≈ **1.88 Hz**

The +9.98 dB asymptote is the reason the fixed input trim described below is
needed ahead of the converter.

### D/A conversion and sample-and-hold (Analog Board 401025101 Rev D, converter section)

- The D/A device is a **TDA1541A**; its AOL/AOR current outputs feed the two
  halves of an NJM4565 I/V amplifier.
- Each I/V feedback network is **4.22 kΩ in parallel with 150 pF**
  (R290/C367 and R291/C381). The idealized impedance is
  `Zf(s) = 4.22k / (1 + s*4.22k*150pF)`, giving a compensation pole near
  **251.5 kHz**. This is I/V compensation, not the audio output filter.
- The drawing labels the I/V outputs **7.0 Vp-p**. Treat that as a schematic
  signal-level reference; a calibrated full-scale specification would require
  the missing test condition.
- 74HC4053 switches U4/U5, **5600 pF** hold capacitors, and buffers implement
  the sample-and-hold paths. Control names include `S/H_1` and `S/H_2`, with
  buffered signals such as `CHAN_1SH` and `CHAN_2SH`.
- Switch timing, settling, and charge injection are not characterized by the
  schematic values alone.

### Output filter and de-emphasis (Analog Board 401025101 Rev D, output section)

The channel-1 signal leaves the sample-and-hold node labelled `CHAN_1SH`
(7.43 Vp-p on the drawing) and enters a NJM4565 third-order multiple-feedback
low-pass, followed by a de-emphasis stage. Channel 2 uses R365/R346/R313,
C386/C382, R269/C364, and R493/R492 in the corresponding positions.

Transcribed netlist used for the continuous-time analysis (`EOP1`/`EOP2` are
ideal op-amp VCVS models with gain 1e6):

```spice
* COMPLETE AUDIO FILTER
* Both NJM4565 stages
* C45 = 22uF

VIN IN 0 AC 1

* INPUT NETWORK
C45 IN N301 22u
R362 N301 N314 4.64k
C397 N314 0 2200p

R361 N314 N315 4.64k
C384 N315 0 0.01u

* FIRST OPAMP STAGE U103/B
R294 N315 N316 4.64k
R270 N315 U103_OUT 9.31k
C368 U103_OUT N316 150p

R494 U103_PLUS 0 9.31k
R495 U103_PLUS 0 9.31k

EOP1 U103_OUT 0 U103_PLUS N316 1e6

* INTERSTAGE NETWORK
R40 U103_OUT U10_MINUS 84.5k

* SECOND OPAMP STAGE U10/B
R42 U10_MINUS U10_OUT 84.5k
C421 U10_MINUS U10_OUT 18p

R515 U10_MINUS N538 39.2k
C514 N538 U10_OUT 470p

R507 U10_PLUS 0 84.5k
R508 U10_PLUS 0 84.5k

EOP2 U10_OUT 0 U10_PLUS U10_MINUS 1e6

* AC ANALYSIS
.ac dec 200 10 100k

.print ac vdb(U10_OUT) vp(U10_OUT)

.end
```

Component path of the reconstruction stage:

1. `C45 = 22 µF` series coupling (DC blocker).
2. `R362 = 4.64 kΩ`, with `C397 = 2200 pF` from the following node to ground.
3. `R361 = 4.64 kΩ`, with `C384 = 0.01 µF` from the following node to ground.
4. `R294 = 4.64 kΩ` into the U103/B summing node.
5. `R270 = 9.31 kΩ` from the U103/B output back to the summing node, with
   `C368 = 150 pF` across that feedback path.
6. `R494 = R495 = 9.31 kΩ` set the non-inverting reference.

With ideal op-amps the nodal equations are

```text
C397 dv1/dt = (vin - v1)/R362 - (v1 - v2)/R361
C384 dv2/dt = (v1 - v2)/R361 - v2/R294 - (v2 - vout)/R270
C368 dvout/dt = -v2/R294
```

The resulting third-order all-pole response has a real pole near **32.7 kHz**,
a complex pair near **19.3 kHz** with **Q ≈ 2.7**, DC gain **1.003**, a
**+7.67 dB** resonance near **18.5 kHz**, and a **−3 dB** corner near
**27.0 kHz**. This resonance follows from the topology and drawn values; it
partly offsets converter droop and the guard band near 18 kHz.

The de-emphasis stage is inverting. The filtered signal reaches the summing
node through one **R40 = 84.5 kΩ**. Feedback is **R42 = 84.5 kΩ** in parallel
with **R515 = 39.2 kΩ** in series with **C514 = 470 pF**, with **C421 = 18 pF**
across the feedback path for HF compensation. The non-inverting reference uses
`R507 = R508 = 84.5 kΩ`. Channel 2 repeats the network with
R39/R41/R516/C516/C420/R505/R506.

Ignoring C421, `Zf(s) = R42 || (R515 + 1/(s*C514))` and
`H(s) = -Zf(s)/R40`. That gives a pole at **2.74 kHz**, a zero at
**8.64 kHz**, **0 dB** DC gain, and **−9.98 dB** HF gain. With matched
components the idealized pre-emphasis/de-emphasis pair is unity in the audio
band. C421 adds a pole around **336 kHz**, well above the audio band.

The continuous-time netlist response (ideal op-amps, nominal parts) is:

| Frequency | U103/B recon | U10/B de-emphasis | Total |
|---:|---:|---:|---:|
| 20 Hz | +0.02 dB | 0.00 dB | +0.02 dB |
| 50 Hz | +0.03 dB | 0.00 dB | +0.03 dB |
| 100 Hz | +0.03 dB | −0.01 dB | +0.02 dB |
| 200 Hz | +0.03 dB | −0.02 dB | +0.01 dB |
| 500 Hz | +0.03 dB | −0.13 dB | −0.10 dB |
| 1 kHz | +0.05 dB | −0.51 dB | −0.46 dB |
| 2 kHz | +0.10 dB | −1.69 dB | −1.59 dB |
| 2.74 kHz | +0.16 dB | −2.68 dB | −2.52 dB |
| 5 kHz | +0.49 dB | −5.24 dB | −4.75 dB |
| 8.64 kHz | +1.49 dB | −7.53 dB | −6.04 dB |
| 10 kHz | +2.07 dB | −8.02 dB | −5.96 dB |
| 15 kHz | +5.42 dB | −9.04 dB | −3.62 dB |
| 18.5 kHz | **+7.67 dB** | −9.38 dB | **−1.71 dB** |
| 20 kHz | +6.90 dB | −9.49 dB | −2.59 dB |

The de-emphasis node is labelled `POSTIN_1` / `POSTIN_2` (7.45 Vp-p on the
drawing) before the later output drivers.

## What was worth modeling

The model targets elements that materially change transfer, headroom, noise,
or nonlinearity in the fixed path:

- the 2.74 kHz / 8.64 kHz emphasis corners and their matched, complementary
  shelf behavior;
- the input trim and output restore that keep the +9.98 dB shelf from driving
  the ADC beyond full scale while leaving the chain unity overall;
- a soft ceiling before the converter and 16-bit quantization, converter
  nonlinearity, and seeded noise on both converter paths;
- the fixed 44.1 kHz <-> 35.7 kHz seam (21:17), since every processed frame
  crosses it and its anti-alias/image behavior is audible;
- deterministic per-channel behavior with fixed seeds, so results are
  repeatable.

## What was not modeled, and why

- The exact internal response of the Analog Board's "18 KHz" block is not
  shown: its order, poles, and ripple cannot be reconstructed from the
  surrounding parts or from the datasheets.
- 74HC4053 sample-and-hold settling, aperture timing, and charge injection
  are not characterized by nominal capacitance values. The library therefore
  has no hold/droop stage.
- Absolute voltages such as 7.0 Vp-p, 7.43 Vp-p, and 7.45 Vp-p depend on the
  calibration and test conditions used for the drawing. The library works in
  normalized floating-point levels and does not claim calibrated analog
  full scale.
- The third-order MFB reconstruction resonance and the C421 compensation pole
  lie at or above the 22.05 kHz host Nyquist. They are transcribed above for
  reference but are not reproduced as digital biquads in this library.
- Board tolerances, op-amp non-idealities, parasitics, and measured production
  spread are unknown from the documents; no per-channel tolerance model is
  asserted.

## What is modeled in `dp4_io`

The public headers live in `include/dp4_io/` and use the `dp4_io_` symbol
prefix. The fixed chain maps to the schematic as follows.

**Input chain** (`dp4_io_input`, 44.1 kHz -> 35.7 kHz):

1. Boundary sanitisation: NaN becomes zero; finite values and infinities are
   clamped to `[-2.0, +2.0]`.
2. Fixed **−9.84 dB** line gain. The +9.98 dB shelf asymptote would otherwise
   let a full-scale pre-emphasised tone reach about +9.39 dB, above the ADC
   input range. The trim applies even when later optional stages are off.
3. Pre-emphasis: a first-order digital shelf at 44.1 kHz, implemented as a
   stereo transposed-direct-form-II biquad. Coefficients are computed in
   `double` from **2.74 kHz** and **8.64 kHz** with bilinear prewarping at
   their geometric mean; state is `float`. Inverting polarity is dropped.
4. Threshold-based, stateless Padé [3/2] soft clip. Below `|x| = T` it is
   linear; above it follows `z*(27 + z^2)/(27 + 9*z^2)` with
   `z = (|x| - T)/(1 - T)` clamped to `0 .. 3`, reaching `+/-1.0` at
   `|x| = T + 3*(1 - T)`. `dp4_io_input` uses the default `T = 0.98`
   (`DP4_IO_SOFTCLIP_DEFAULT_THRESHOLD`).
5. A fixed 21:17 decimator is always active. The default backend uses the
   vendored SpeexDSP resampler at quality 4; the optional custom backend uses
   an 8th-order elliptic anti-alias filter (four SOS sections) followed by
   4-point Catmull-Rom fractional decimation.
6. Optional CX20018-style 16-bit ADC at 35.7 kHz: round-half-up quantiser,
   fixed 2nd/3rd-order nonlinearity (`h2 = 7.071e-5`, `h3 = 1.414e-4`, about
   0.005% THD at 0 dBFS), and seeded uniform-LCG noise with full-band sigma
   `2.9839e-5` FS (`-87 dB` in a 20 kHz band at 35.7 kHz). Left/right seeds
   are fixed at `987654321` and `987654322`. There is no S/H stage or level
   tracking.

**Seam:** `dp4_io_input_process()` emits a finite 35.7 kHz stereo stream;
`dp4_io_output_process()` consumes it. The output chain does not sanitise it
again.

**Output chain** (`dp4_io_output`, 35.7 kHz -> 44.1 kHz):

1. Optional TDA1541A-style model-rate 16-bit DAC quantiser with per-channel
   seeded mismatch tables (passive-divider errors in the lower ten bits, DEM
   errors in the upper six), a static 2nd-order bow of `1.5e-5`, and seeded
   noise at about `-110 dB` in a 20 kHz band. It is a zero-delay same-rate
   stage; no separate reconstruction biquad or hold model is applied.
2. A fixed 17:21 interpolator is always active. The default backend uses
   SpeexDSP at quality 2; the custom backend evaluates Catmull-Rom at the
   model rate before a four-section 8th-order elliptic anti-imaging filter at
   44.1 kHz.
3. Optional de-emphasis at 44.1 kHz: the complementary first-order shelf,
   using the same 2.74 kHz / 8.64 kHz prewarped biquad design with numerator
   and denominator swapped. This is the idealized matched shelf from the
   de-emphasis network, not a fit of the full U10/B network including C421.
4. Fixed **+9.84 dB** output line gain restores the input trim, leaving the
   default chain unity at midband.

All rates, gains, thresholds, converter parameters, and seeds are fixed
constants; there is no runtime rate or mode configuration beyond the enable
masks. Processing functions do not allocate and preserve state across
arbitrary block sizes.

## References

- Ensoniq DP/4+ service schematics: **Analog Board, 401025101 Rev D** and
  **Digital Board, 401024201 Rev C**.
- Philips, *TDA1541A Stereo high performance 16-bit DAC*, February 1991
  datasheet — converter architecture and published specifications.
- CX20018 datasheet — A/D converter component reference.
