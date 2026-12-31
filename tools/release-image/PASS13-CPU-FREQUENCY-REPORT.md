# Pass 13 Green CPU Frequency Investigation

## Hardware readback

- Kernel: Linux 4.4.189, `cpufreq-dt`.
- Policy: CPU0–CPU3; all four cores online.
- Supported governors: `interactive`, `conservative`, `userspace`,
  `powersave`, `ondemand`, `performance`, `schedutil`.
- Stock policy limits: 1,008,000–1,296,000 kHz.
- Normal governor: `ondemand`.
- A current read after the reversible test showed 1,200,000 kHz and governor
  `ondemand`.
- Five 100 ms policy samples during warm Home restarts reached 1,296,000 kHz
  under `ondemand`.

Early-boot frequency transitions were not sampled because doing so would add a
boot-path sampler. The experiment did not change core online state, voltage,
thermal policy or the stock frequency range.

## Reversible governor comparison

The Home service was restarted warm five times with each governor. Timings
measure application entry to the first interactive Home frame:

| Governor | Samples | Minimum | Median | Maximum |
|---|---|---:|---:|---:|
| `ondemand` | 820, 836, 817, 815, 822 ms | 815 ms | 820 ms | 836 ms |
| `performance` | 832, 796, 801, 841, 813 ms | 796 ms | 813 ms | 841 ms |

The 7 ms median gap is smaller than the within-group spreads and the ranges
overlap. `performance` is not a reliable improvement. It was reverted after
each trial; Green was confirmed back on `ondemand` with stock limits.

The quick tests began around 57–59 °C and the last sensor sample was about
65.4 °C. This is a short observation, not a steady-state thermal evaluation.
No thermal safeguards were modified. Because the timing benefit is not
significant and the temperature rose, no temporary boot-performance policy,
systemd unit or governor change is included.

## Result

CPU frequency scaling is not demonstrated to explain the cold/warm SDL gap.
The data does not justify an early performance governor. Repeated physical
cold-boot comparison of a policy change would be needed before reconsidering
it; no such policy change is proposed by Pass 13.
