# Omega FET-76: 60 Hz comparison against analog 1176LN behavior

Date: 2026-09-05

## Tested artifact

- Target: `net10.0`, `linux-x64`
- Native AOT DSP: `libOmegaFet76Dsp.so`
- DSP SHA-256: `3134850a9cd07835abd66c777374d849f7658fe5851eb2e4bc898a4865a2a694`
- CLAP wrapper SHA-256: `90ad40808d947b83e57b841e08f275f9e8f4dda2d8160bc8e867a3f616ac71f1`

## Method

The exact Native AOT DSP used by the CLAP plug-in was exercised directly.

Primary test conditions:

- sample rate: 48 kHz
- sine frequency: 60 Hz
- source level: -18 dBFS peak
- ratio: 4:1
- attack: 0.8 ms
- release: 1.1 s
- mix: 100% wet
- output: 0 dB
- input drive: +5.5 dB
- settled gain reduction: 4.0879 dB
- FFT analysis: final 5 seconds, exactly 300 cycles, harmonics 2 through 20

The 4 dB GR operating point was chosen because Universal Audio's operating guidance commonly targets approximately 3-5 dB of gain reduction, while 1.1 s is the release condition named in the published hardware distortion specification.

## Primary 4:1 result

| Measurement | Omega FET-76 |
| --- | ---: |
| Settled GR | 4.0879 dB |
| THD, harmonics 2-20 | 0.64660% |
| H2 | approximately 0% |
| H3 | 0.64560% |
| H5 | 0.02476% |
| H7 | 0.01644% |
| H9 | 0.01297% |

The distortion signature is almost completely odd-order, with the third harmonic dominating.

## Gain-reduction sweep

| Approximate GR | Input drive | THD | H3 |
| ---: | ---: | ---: | ---: |
| 0.92 dB | +1.25 dB | 0.24494% | 0.24460% |
| 2.97 dB | +4.00 dB | 0.46112% | 0.46015% |
| 4.09 dB | +5.50 dB | 0.64660% | 0.64560% |
| 5.02 dB | +6.75 dB | 0.85504% | 0.85409% |
| 10.07 dB | +13.50 dB | 3.67737% | 3.67351% |

## Ratio behavior at the same +5.5 dB input drive

| Mode | Settled GR | THD | H3 |
| --- | ---: | ---: | ---: |
| 4:1 | 4.0879 dB | 0.64660% | 0.64560% |
| 20:1 | 5.1781 dB | 0.64966% | 0.64807% |
| ALL | 7.6776 dB | 1.09987% | 1.09840% |

ALL mode is directionally dirtier, but this implementation currently uses a 30:1 ratio plus detector bias and stronger saturation rather than modeling the hardware's changing bias points and program-dependent time behavior.

## Output-drive test

At identical input and compression settings:

| Output control | THD |
| ---: | ---: |
| -12 dB | 0.6466021% |
| 0 dB | 0.6466023% |
| +12 dB | 0.6466024% |

This confirms that the current Output control scales the already-colored signal but does not drive a nonlinear output stage.

## Analog 1176LN reference

Universal Audio publishes these relevant hardware characteristics for the 1176LN:

- frequency response: 20 Hz to 20 kHz, +/-1 dB
- distortion: less than 0.5% THD from 50 Hz to 15 kHz with limiting
- attack: 20 microseconds to 800 microseconds
- release: 50 ms to 1.1 s
- gain reduction is based on a FET used as a voltage-controlled variable resistor in a divider ahead of the preamplifier
- the classic D/E-era output chain uses a class-A line amplifier and custom output transformer that participates in its feedback network

References:

- Universal Audio, 1176LN Classic Limiting Amplifier support/specifications
- Universal Audio, 1176LN / 2-1176 technical circuit documentation
- Universal Audio, 1176 Classic FET Compressor documentation

This is a comparison against published hardware specifications and topology, not a capture of a specific physical 1176 unit and not a SPICE simulation of every component tolerance.

## Findings

1. **Near 3 dB GR, the current plug-in falls under the published 0.5% THD ceiling.** At 2.97 dB GR it measured 0.4611%.
2. **At the representative 4 dB GR point, it is too nonlinear for the published 1176LN ceiling.** 0.6466% is about 29% above 0.5%.
3. **The harmonic balance is overly idealized.** The symmetric `tanh` color stage produces essentially no even-order content and a very strong third harmonic.
4. **Output-stage character is missing.** Changing Output by 24 dB total does not materially change THD, unlike the documented behavior of the analog 1176 family where output drive contributes distortion.
5. **ALL mode is only behaviorally approximate.** It becomes more distorted, which is directionally correct, but the hardware changes circuit bias and attack/release behavior rather than simply using a fixed 30:1 ratio and stronger saturation.

## Recommended next DSP revision

For closer circuit behavior:

1. Reduce the current pre-output symmetric saturation so 4-5 dB GR at 60 Hz remains below the analog 0.5% benchmark before adding stage-specific distortion.
2. Replace the single `tanh` coloration stage with separate nonlinear blocks for the FET attenuator and output amplifier.
3. Add a frequency-dependent transformer/output-stage model after the Output control so Output drive changes THD and low-frequency behavior.
4. Introduce controlled asymmetry so the model can generate a realistic mixture of even and odd harmonics instead of mathematically suppressing the even series.
5. Rework ALL mode around changed detector/bias/time constants and a ratio in the analog family rather than a fixed 30:1 shortcut.
6. Add this 60 Hz test as a permanent regression gate alongside 1 kHz and swept-frequency tests.
