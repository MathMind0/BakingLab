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
| `-timeout=SEC` | Abort the bake and exit with code 2 after this many seconds |
| `-label=TEXT` | Printed in the report |
| `-out=PATH` | Writes the raw light map (magic BLMF, float4 texels, slice major) |
| `-ref=PATH` | Compares the bake against a raw light map and reports RMSE |
| `-bvh=MODE` | `dynamic` (default), `static`, `highq`. Experiment knob, see below. |

Runs are reproducible: the integration sample sets are seeded with `-seed`, and the RNG used by
bounces after the first is reseeded per batch so the result does not depend on thread scheduling.
Residual variation is under 0.3% and comes from the progressive accumulate read-modify-write race.

## Reference light map

`ref_box_64_sg5.raw` was produced from the Box scene at 64 light map, SG5, RunningAverageNN, CMJ
with a sqrt sample count of 300, i.e. 90k samples per texel:

```
BakingLab.exe -bench -scene=0 -lightmap=64 -samples=300 -out=Tools\bench\ref_box_64_sg5.raw
```

Regenerate it only if the estimator itself changes, since it is the anchor for every quality
comparison.

## Baseline on this machine

RTX 4090, remote desktop session, `GetNumThreads()` returns `processor count - 1`:

- perf profile: 10.3 s to 10.8 s median, run to run spread of about 5% from background load
- quality profile: `rel_rmse` 0.1289 at 16x16 samples, 0.0015 at 100x100 samples

The 5% spread means single runs are not enough to judge a few percent change. Compare builds
interleaved, several runs each, and use the minimum as the least contended estimate.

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

### Low discrepancy samples for bounces after the first

Bounces after the first used `RandomFloat2()` for the sun, area light and BRDF samples. Feeding them
a scrambled Hammersley table indexed by `(sample index, dimension)` measured as follows, error
against the reference light map, interleaved:

| sqrt samples | pure random | Hammersley |
| --- | --- | --- |
| 16 | 0.129048 | 0.128981 |
| 100 | 0.001777 | 0.005635 |

Neutral at low sample counts and three times worse at high sample counts. Every texel consumes the
same table, so the residual error becomes correlated across the whole light map and no longer
averages out spatially. The change was reverted.

The lesson for the remaining work is that reducing variance per texel is not enough on its own,
the error also has to stay decorrelated between neighbouring texels.
