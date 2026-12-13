# Headless APU (gbrt) harness to WAV

Renders the APU of the `gbrecomp` runtime (`runtime/src/audio.c`) with
deterministic sequences of register writes and records 16-bit PCM mono WAV. No ROM,
no screen, no audio device. It exists to measure audio change by number
(RMS, peak, spectrum, aliasing dB) instead of judging by ear.

## Build and run

Exact command (PowerShell, no extra PATH needed):

```
C:\msys64\usr\bin\bash.exe C:\dev\oracle-recompiled\platform3ds\audio\build-harness.sh
```

The script does `export PATH="/mingw64/bin:/usr/bin:$PATH"`, compiles with
`/c/msys64/mingw64/bin/gcc.exe` (16.2.0), runs the four old scenarios, the
aliasing comparison in three configurations and the five pan measurements.

Manual equivalent:

```
C:\msys64\usr\bin\bash.exe
export PATH="/mingw64/bin:/usr/bin:$PATH"
cd /c/dev/oracle-recompiled/platform3ds/audio
/c/msys64/mingw64/bin/gcc.exe -O2 -std=c11 -Wall -Wextra \
    -I/c/dev/oracle-recompiled/gbrecomp/runtime/include \
    -I/c/dev/oracle-recompiled/gbrecomp/runtime/src \
    -o harness.exe harness.c /c/dev/oracle-recompiled/gbrecomp/runtime/src/audio.c -lm
./harness.exe mix                          # 44100 Hz, no filter (historical default)
./harness.exe alias a.wav 32768 4          # 32768 Hz with 4x oversampling and FIR
./harness.exe p1 pan_p1.wav 32768 4 1      # channel 1 alone, with pan on
```

Usage: `harness.exe <pulse|wave|noise|mix|alias|p1|p2|p3|p4> [out.wav] [rate_hz]
[oversample] [pan]` (without the second argument it writes `<scenario>.wav` in the
current directory; without the last three it uses 44100 Hz, oversample 1 and
pan 0).

`p1` to `p4` play a single channel, with NR51 = 0xFF (on at both terminals), to
measure where in the stereo field the runtime placed that channel. The last
argument, `pan`, turns on the `gb_audio_set_pan(apu, 1)` mode.

Careful: calling `gcc.exe` by absolute path **without** `/mingw64/bin` in PATH
fails with exit 1 and no message at all, because the driver does not find the
`cc1.exe` DLLs. The script already takes care of that.

## Runtime quality API

`runtime/include/audio.h` exposes five new functions:

```
int gb_audio_configure(void* apu, int out_rate, int oversample);
int gb_audio_get_output_rate(const void* apu);
int gb_audio_get_oversample(const void* apu);
int gb_audio_set_pan(void* apu, int on);
int gb_audio_get_pan(const void* apu);
```

- `out_rate` is the rate delivered to the `on_audio_sample` callback.
- `oversample` (1 to 8) is the internal synthesis factor: the APU runs at
  `out_rate * oversample` and every sample goes through a low-pass FIR before
  being decimated. With 1 the chain is the old one, with no filter.
- With nothing configured, the default is `44100` with oversampling `1`, identical to the
  previous behavior.
- `gb_audio_reset()` preserves the configuration (rate, factor and FIR
  coefficients); before, the `memset` zeroed everything, and a DIV reset in the
  middle of the game would bring quality back down to the default.

### Per-channel pan

Off (default) is the hardware behavior: NR51 decides, channel by channel,
whether it goes only to the left, only to the right or to both, with no middle
ground. On replaces that switch with a fixed position per channel, in Q8
gain (256 = 1.0):

| channel | left | right | position | ratio measured by the harness |
|---|---|---|---|---|
| 1, pulse A | 384 (1.50) | 128 (0.50) | left | +9.95 dB |
| 2, pulse B | 128 (0.50) | 384 (1.50) | right | -9.95 dB |
| 3, wave | 256 (1.00) | 256 (1.00) | center | 0.00 dB |
| 4, noise | 192 (0.75) | 320 (1.25) | slight right | -4.28 dB |

The measured ratio is not exactly the table one because the gain is applied as an
integer per sample: `(15 * 384) >> 8 = 22` and `(15 * 128) >> 8 = 7`, which gives
3.14 instead of 3.00. The number in the table is what comes out of the harness,
not what the arithmetic predicted.

With pan on, the game routing is overridden: an effect that Oracle sends entirely
to the left now stays at the fixed place from the table. That is why the default
is off and the test is A/B on the device, with the X button.

The peak does not rise: in the `mix` scenario, 32768 Hz with 4x, the measured peak
was 27881 with pan off and 27092 with it on, and RMS fell 2.5% (7158.19 to
6978.26). The sum per side is at most 1.5, so no single channel reaches the old
peak of 7680.

### Timing

The integer counter of cycles per sample (`sample_period = 95`) became a
Q16 accumulator (`sample_inc`, `sample_acc`): each step adds `ciclos << 16` and emits
while the accumulator goes past the increment. That removes the limitation that the
rate had to divide 4194304 and fixes the tuning in the historical case: before, the
effective rate was `4194304 / 95 = 44150.57 Hz` recorded as 44151, an error of 0.35%;
now 44100 or 32768 come out exact.

32768 and 131072 (32768 * 4) divide the APU clock: 128 cycles per output sample
and 32 per internal sample. That is why the tuning of every wave comes out exact.

### Filter

`apu_design_fir()` designs a Hann-windowed sinc with 191 coefficients in Q15,
cutoff at 15 kHz, DC gain normalized to exactly 32768 (the rounding remainder goes
into the center coefficient). 191 taps at the internal rate of 131072 Hz
give a transition of approximately 690 Hz around the cutoff: 15 kHz passes, and at
16.384 kHz (the output Nyquist) the measured attenuation is more than 70 dB.

## Output per scenario

Every scenario now prints, in addition to the RMS and the peak of the mono mix,
`rms_l`, `rms_r`, `razao_lr_db` (positive = more energy on the left),
`peak_l` and `peak_r`, measured in the stereo callback before any averaging.

Each run prints to stdout:

```
scenario=<name>
sample_rate_hz=<configured rate>
oversample=<factor>
samples=<recorded samples>
seconds=2.000
rms=<rms in 16-bit PCM scale>
peak=<largest |sample|>
f0_hz=<measured fundamental>
fundamental_db=<level of the fundamental>
espuria1_hz= / espuria1_db=   (three largest peaks outside the fundamental)
sfdr_db=<distance in dB between the fundamental and the largest spur>
alias_previsto_hz=4681 nivel_db=<...> atenuacao_db=<...>
alias_previsto_hz=14043 nivel_db=<...> atenuacao_db=<...>
wav=<file>
wav_bytes=<...>
```

The spectrum comes from a 4096-point FFT with a 4-term Blackman-Harris window
(sidelobes at -92 dB, so a peak far from the fundamental is a real signal and not
window leakage), over the slice from 8000 to 12096 samples.

## The `alias` scenario and the filter proof

A fixed 50% duty square wave at `131072 / 14 = 9362.3 Hz`
(NR13/NR14 = freq 0x7F2), with no sweep and no envelope. The frequency was chosen:

- above a quarter of the output rate, so no legitimate harmonic (only the odd
  ones exist, because 50% duty cancels the even ones) falls below 16 kHz: the only
  legitimate component below Nyquist is the fundamental itself;
- `n = 14` is not a divisor of 4, so the aliases do not land on top of harmonics,
  which was the flaw of the first test-tone attempt (with `n = 148` every alias
  coincided with a harmonic and the three configurations measured the same).

With no filter, the 3rd harmonic (28087 Hz) folds to 4681 Hz and the 5th
(46811 Hz) to 14043 Hz. Measured in the harness, 2 s per run:

| configuration | SFDR | alias 4681 Hz | alias 14043 Hz | RMS | peak |
|---|---|---|---|---|---|
| A: 44100 Hz, no filter (old 3DS behavior) | 9.2 dB | -46.9 dB | -48.8 dB | 5431 | 7680 |
| B: 32768 Hz, no filter | 8.7 dB | -8.7 dB | -12.5 dB | 5028 | 7680 |
| C: 32768 Hz, 4x oversampling with FIR | 73.3 dB | -73.3 dB | -77.7 dB | 5185 | 8558 |

In A the aliases do not land at 4681/14043 because the rate is different: they
show up at 16010 Hz (-9.2 dB below the fundamental) and 2713 Hz (-13.4 dB). That
is, the old configuration had equally strong aliasing, just at other frequencies.

Cost measured in the other four scenes (44100/os1 against 32768/os4):

| scene | RMS os1 | RMS os4 | change | peak os1 | peak os4 |
|---|---|---|---|---|---|
| pulse | 3281.96 | 3278.56 | -0.10% | 7680 | 8374 |
| wave | 2075.07 | 2055.19 | -0.96% | 4096 | 4506 |
| noise | 3061.39 | 3023.17 | -1.25% | 7680 | 8759 |
| mix | 7183.90 | 7158.19 | -0.36% | 27136 | 27881 |

There is no audible volume loss. The peak rises from 2.7% to 14% because of Gibbs
overshoot from the filter (the square wave step stops being instantaneous), and the
worst case measured, all four channels together, sits at 27881 out of 32767 = 85%
of full scale: there is still 15% of headroom before clipping.

## Coverage of each scenario

2 seconds each, writes scheduled by sample index at 44100 (the runner converts to
cycles, so the musical content is the same at any rate).

- **pulse** (`pulse.wav`): NR10..NR14 of channel 1 with both sides on
  (NR51=0x11).
  - NR10: sweep period 2 / add / shift 7 at the start and sweep period 2 / sub /
    shift 5 from 0.5 s on (positive and negative sweep).
  - NR11: duty 50% (0x80) and then duty 25% (0x40).
  - NR12: vol 15 with envelope add period 3, then vol 10 sub period 5, vol 12
    sub period 2 and vol 15 add period 1.
  - NR13/NR14: trigger with freq 512 (686 Hz), retriggers with 1152, 1520 and
    sweep turned off at the end. Peak 7680 = 15 * 8 * 64.
- **wave** (`wave.wav`): NR30..NR34 of channel 3 with both sides on
  (NR51=0x44).
  - NR30 turns the DAC on, NR31 zeroes the length, NR32 goes through 100% / 50% / 25% / 100%,
    NR33/NR34 trigger with freq 1792 (256 Hz) and retrigger with 1536.
  - The Wave RAM has 16 bytes (0xFF30 to 0xFF3F) = 32 4-bit samples, and
    `audio.c` stores that in `uint8_t wave_ram[16]` with `wave_pos` in 0..31 and
    index `wave_pos / 2` (0..15): **all** bytes are read. The test pattern
    writes `i * 8` at 0xFF30 + i for i from 0 to 31, but from 0xFF40 on it is not
    Wave RAM (those are LCD and other registers), so only the first 16 bytes
    count and the maximum nibble of the resulting pattern is 8. That is why the
    measured peak is 4096 = 8 * 512, and not 7680.
- **noise** (`noise.wav`): NR41..NR44 of channel 4 with both sides on
  (NR51=0x88).
  - NR41 length, NR42 vol 15 add period 3, then vol 10 sub period 5 and vol 15 add
    period 7 with retrigger.
  - NR43 goes through divisor/shift (0x33, 0x5F, 0x1F, 0x71): 15-bit and 7-bit
    mode (bit 3), that is, white noise and metallic noise.
  - NR44 triggers and retriggers.
- **mix** (`mix.wav`): the four channels at the same time with NR51=0xFF and NR50=0x77.
  - Channel 1 (freq 512), channel 2 (duty 25%, freq 1408), channel 3 (pattern of 32
    bytes, freq 1792) and channel 4 (shift 3 / divisor 3).
  - At 29434 and 60000 samples (roughly 1/3 and 2/3 of the stretch) they all change:
    ch1 envelope, ch2 freq, ch3 level and ch4 divisor, with retriggers.
  - Peak 27136 with no filter: sum of the four channels at maximum master volume,
    below 32767 (it does not clip). It is the scenario with the highest RMS.
- **alias** (`alias*.wav`): described above, and it is what measures the filter.
- **p1 to p4** (`pan_p1.wav` to `pan_p4.wav`): a single channel with NR51=0xFF, 32768
  Hz at 4x and pan on. The four pulses use freq 0x7F2 (9362 Hz) and duty
  50%, the wave uses the same pattern and freq 0x600, and the noise uses shift 3 / divisor 3.
  All with fixed volume (0xF0, no envelope) so that RMS does not vary during the 2 s.
  Measured: p1 +9.95 dB (left), p2 -9.95 dB (right), p3 0.00 dB (center),
  p4 -4.28 dB (slight right).
- **mix with and without pan** (`pan_mix_off.wav`, `pan_mix_on.wav`): the same
  `mix` scenario in both positions of the button, to prove that the peak does not
  change bracket. With pan off: RMS 7158.19, peak 27881, ratio 0.00 dB. On:
  RMS 6978.26, peak 27092, ratio -1.08 dB (2.5% less energy and 3.2% more
  energy on the right, consistent with pulse B and noise pulled to the right).

## Coupling with the runtime

`audio.c` uses only `ctx->apu` and, when emitting a sample, `gb_audio_callback`.
Nothing from the PPU, timer, serial, joypad or ROM.

`harness.c` defines `gb_audio_callback` with the same body as `runtime/src/gbrt.c`:
if `ctx->callbacks.on_audio_sample` exists, it calls it. Synthesis remains 100%
`audio.c`; the harness only swaps the destination of the sample (a file instead of a
sound card), which is exactly the role of the platform callback.

## Regression measurement

To compare before/after an audio change, run `build-harness.sh` and keep the
numbers: RMS and peak show a level change, `sfdr_db` and the two
`alias_previsto` lines show an aliasing change, `razao_lr_db` shows a change of
position in the stereo field. The WAV files are small (176444 bytes at 44100, 131116 at
32768) and can go into a hash.

## Files

- `harness.c` - standalone main, register write tables per scenario, FFT, stereo
  analysis and WAV recorder.
- `build-harness.sh` - build with the mingw64 gcc, five scenarios, the three
  aliasing configurations and the five pan measurements.
- `pan_p1.wav` to `pan_p4.wav`, `pan_mix_off.wav`, `pan_mix_on.wav` - outputs of the
  pan measurement, 131116 bytes each.
- `README.md` - this file.
