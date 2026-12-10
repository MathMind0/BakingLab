# Bake benchmark

Command line harness for measuring bake wall clock time and light map quality. It runs the
application unattended: it applies a fixed configuration, bakes to completion, prints a report and
exits, so results can be compared across code changes.

## Running

```powershell
# Sponza, 256 light map, 64x64 samples: bake wall clock time
pwsh Tools/bench/run_bench.ps1 -Profile perf

# Box, 64 light map, 16x16 samples: light map error against the stored reference
pwsh Tools/bench/run_bench.ps1 -Profile quality
```

Both profiles take `-Repeat` (default 3) and report min/median/max.

## Options

| Option | Meaning |
| --- | --- |
| `-bench` | Enables the harness. Without it the app runs interactively as usual. |
| `-scene=N` | 0 = Box, 1 = WhiteRoom, 2 = Sponza |
| `-lightmap=N` | Light map resolution |
| `-samples=N` | Square root of the sample count per texel (clamped to 400) |
| `-mode=N` | Bake mode index, 8 = SG5 |
| `-solve=N` | Solve mode index, 4 = RunningAverageNN |
| `-sampler=N` | Sample mode index, 4 = CMJ |
| `-seed=N` | Seed for the integration samples and the per batch RNG |
| `-threads=N` | Bake with exactly this many threads instead of `processor count - 1` |
| `-bluenoise=N` | 0 = off (default), 1 = per texel rotation, 2 = per group rotation |
| `-timeout=SEC` | Abort the bake and exit with code 2 after this many seconds |
| `-label=TEXT` | Printed in the report |
| `-out=PATH` | Writes the raw light map (magic BLMF, float4 texels, slice major) |
| `-ref=PATH` | Compares the bake against a raw light map and reports RMSE |
| `-bvh=MODE` | `dynamic` (default), `static`, `highq`. Experiment knob, see below. |

## Report

`rel_rmse` is the error over all basis slices and colour channels, normalized by the RMS of the
reference. `low_freq_rmse` is the more useful one when judging blotches: the luminance error field is
blurred with a 3x3 box before taking the RMS, which approximates what survives the bilinear filter
when the light map is sampled on a surface. Per texel error mostly averages away.

## Reproducibility

The bake used to be scheduling dependent, which made every measurement suspect:

- The progressive accumulators live in `bakeResults` and were read-modify-written by whichever
  thread owned the batch. Two batches for the same group at different sample indices could overwrite
  each other's running average state.
- The RNG used by bounces after the first was a per thread stream, so the samples a texel received
  depended on which thread happened to process it.

Both are fixed. Each bake group now holds a spin lock for the duration of its batch, so the sample
order inside a group is strictly sequential, and the per batch RNG is seeded from
`(seed, groupIdx, sampleIdx)`. Measured on the Box scene at 100x100 samples, run to run spread went
from 41% to 0.02%, and different thread counts now agree to within 0.7%.

Note that the fix also changed the absolute numbers. Before it, the light map matched a reference
light map that had been produced with the same lost-update behaviour, so the good looking `rel_rmse`
of 0.0015 was self-consistent rather than accurate. The honest value for 100x100 samples against a
clean 300x300 reference is about 0.0348. Any measurement made before this fix should be re-run.

The group lock costs a few percent on the perf profile (10.3-10.8 s before, about 11.0 s after). It
costs much more on light maps with few groups relative to the thread count, because then the lock is
contended: Box at 64 light map has only 64 groups for 63 threads.

## Reference light maps

All three were produced with the current estimator, SG5, RunningAverageNN, CMJ:

```
BakingLab.exe -bench -scene=0 -lightmap=64  -samples=300 -out=Tools\bench\ref_box_64_sg5.raw
BakingLab.exe -bench -scene=1 -lightmap=64  -samples=300 -out=Tools\bench\ref_whiteroom_64_sg5.raw
BakingLab.exe -bench -scene=0 -lightmap=128 -samples=100 -out=Tools\bench\ref_box_128_sg5.raw
```

Regenerate them whenever the estimator changes, since they are the anchor for every quality
comparison. A mismatch between the reference and the current estimator produces meaningless numbers.

## Baseline on this machine

RTX 4090, 64 logical processors, `GetNumThreads()` returns 63:

- perf profile: min 10.1 s, but background load pushes individual runs to 13 s. Use the minimum.
- quality profile, Box 64 at 16x16 samples: `rel_rmse` 0.12, `low_freq_rmse` 0.42
- quality profile, Box 64 at 100x100 samples: `rel_rmse` 0.0348, `low_freq_rmse` 0.0038
- benchmark noise: 0.02% at 100x100 samples, 0.25% at 16x16, 0.68% at 40x40

The noise floor means a few percent change needs interleaved runs to resolve. Below that, treat the
difference as unmeasured.

## Measured and rejected

### Static BVH (`RTC_SCENE_STATIC`)

The geometry is uploaded once and never modified after `rtcCommit`, so flagging the scene static
looked like an obvious win. Interleaved A/B, Sponza, 256 light map, 64x64 samples:

| build | min |
| --- | --- |
| dynamic (shipping default) | 10.809 s |
| static | 11.800 s |
| static + `RTC_SCENE_HIGH_QUALITY` | 12.279 s |

The dynamic builder is about 9% faster and the high quality builder about 14% slower for the highly
incoherent hemisphere rays used while baking, so the dynamic builder stays. The `-bvh` switch
remains so this can be repeated on other scenes.

This was measured before the reproducibility fix. The comparison is a wall clock race between two
builds measured interleaved, so the conclusion stands, but the absolute seconds should be re-taken.

### Low discrepancy samples for bounces after the first

Bounces after the first used `RandomFloat2()` for the sun, area light and BRDF samples. Feeding them
a scrambled Hammersley table indexed by `(sample index, dimension)` measured neutral at low sample
counts and three times worse at high sample counts. Every texel consumed the same table, so the
residual error became correlated across the whole light map and no longer averaged out spatially.
The change was reverted.

### Blue noise dithering of per texel sample sets

Each texel got its own Cranley-Patterson rotation, with the offsets assigned by a blue noise rank
mask so neighbouring texels would land at opposite ends of the domain. The white noise control used
an integer hash instead of the mask, to separate "any decorrelation helps" from "the blue noise
structure helps". Low frequency error, Box 64, minimum of 5 interleaved runs:

| config | sqrt samples | off | white | blue |
| --- | --- | --- | --- | --- |
| Box 64 | 8 | 0.7323 | 0.7288 | 0.7121 |
| Box 64 | 16 | 0.4158 | 0.4224 | 0.4161 |
| Box 64 | 40 | 0.1768 | 0.1717 | 0.1730 |
| WhiteRoom 64 | 16 | 0.5922 | 0.5971 | 0.5958 |
| Box 128 | 2 | 1.7953 | 1.8196 | 1.8070 |
| Box 128 | 4 | 1.1137 | 1.1146 | 1.1255 |
| Box 128 | 8 | 0.6760 | 0.6767 | 0.6671 |

The sign flips between configs and blue noise never separates from the white noise control.

The reason it cannot help here: the CMJ pattern is already drawn per texel from `rng.RandomUint()`
and the samples are shuffled, so neighbouring texels are already decorrelated before any dithering.
There is no correlation left for blue noise to remove.

Kept as a setting rather than removed, because the effect is visible rather than statistical: it
does not reduce the error, it moves where the error sits, and that is worth judging by eye. Set
`Blue Noise Mode` in the Baking group to `Per Texel` to try it. Default is `Off`.

### Blue noise dithering of per group sample tables

Retried at the group level, since the baker keeps only `numThreads` sample tables and picks them
with `groupIdx % numThreads`. Same outcome, again with a white noise control: +1.8%, -1.4% and +2.1%
across three configs, sign flipping. Available as `Per Group` in the same setting.

The confusing part is that the thread count really does change the result a lot (8 tables measure 7x
worse than 63), but assigning each group its own rotation does not recover that. That difference
comes from the tables being different samples of the same distribution, not from the reuse being
systematically biased, so it is luck of the draw rather than a defect to fix.

## Where the remaining headroom is

Four measurements now say the same thing: the error is dominated by the variance of a single texel's
estimate, and rearranging which sample lands where does nothing. Neither low discrepancy sequences,
nor blue noise in two different placements, nor the BVH build mode moved the needle in a reproducible
direction.

What has not been tried, and what the evidence points at:

- More samples per texel, i.e. adaptive sampling that spends its budget where variance is high
- Reusing already converged estimates, i.e. an irradiance cache
- Filtering the result, i.e. a denoiser

A post filter is the only one of the three that directly targets what the user sees, since it can
suppress low frequency error after the fact instead of trying to avoid creating it.
