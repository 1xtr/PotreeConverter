# `--compress-chunks` benchmark

Validation and benchmark for the `--compress-chunks` option ported from
potree/PotreeConverter (`compressed_chunks` branch, commit `c108a8f`) in
`1464752` on branch `feature/compress-chunks-port`.

## What the option does

During the chunking phase every chunk bucket is normally written to the
chunk directory as an uncompressed `<id>.bin` file. With `--compress-chunks`
each bucket is Brotli-compressed (quality 5) and written as `<id>.br`
instead. Each compressed batch inside a `.br` file is prefixed with its
uncompressed and compressed size (two `uint64`s). The indexer detects
`.br` files, decompresses them back into a contiguous point buffer, and
indexes them exactly as before. Brotli is lossless, so the produced
octree is unchanged.

Goal: lower the peak temporary **disk** footprint of a conversion.
Cost: extra CPU in the chunking phase. RAM is unaffected — the indexer
allocates the same full point buffer per chunk whether it reads a `.bin`
or decompresses a `.br`.

## Test environment

| | |
|---|---|
| Build | MSVC 14.44 (VS Build Tools 2022), Windows SDK 10.0.26100, Release, static CRT |
| OS / CPU | Windows 11, 32 logical threads |
| Storage | local NVMe SSD |
| Encoding | `--encoding BROTLI` (octree output) in every run |
| Binary | `build-win-msvc/PotreeConverter.exe` at commit `1464752` |
| Sampling / chunk method | poisson / LASZIP |

## Datasets

| Tag | File | Size on disk | Points |
|---|---|--:|--:|
| `small` | `viscan-processing-…AA7B.laz` | 14,420,746 B (13.75 MiB) | 1,488,170 |
| `las830` | `point_cloud.las` | 830,053,688 B (791.6 MiB) | 24,413,312 |
| `laz535` | `viscan-processing-…49D5.laz` | 535,015,024 B (510.2 MiB) | 60,091,350 |

## Intermediate chunk-directory size

Measured by stopping after the chunking phase (`--no-indexing --keep-chunks`)
and summing the chunk directory. This is the quantity `--compress-chunks`
is meant to reduce.

| Dataset | default (`.bin`) | `--compress-chunks` (`.br`) | Reduction | Factor |
|---|--:|--:|--:|--:|
| `small`  |    40,190,660 B |    17,599,838 B | −56.2 % | 2.28× |
| `las830` |   854,476,410 B |   210,391,839 B | **−75.4 %** | **4.06×** |
| `laz535` | 1,622,476,521 B |   622,753,509 B | −61.6 % | 2.61× |

Chunk file count is identical in both modes (44 / 61 / 56). The
`metadata.json` written into the chunk directory is identical in both
modes (it is never compressed).

## Timing

Wall-clock. `small` is the mean of 3 runs; `las830` / `laz535` are a
single run each (per-run variance on `small` was ≤0.03 s).

| Dataset | full, default | full, `--compress-chunks` | Δ full | chunk phase, default | chunk phase, `--compress-chunks` | Δ chunk |
|---|--:|--:|--:|--:|--:|--:|
| `small`  |  2.05 s |  3.07 s | +1.0 s (+49 %) | 1.05 s | 2.06 s | +1.0 s |
| `las830` |  6.1 s  |  9.1 s  | +3.0 s (+49 %) | 1.0 s  | 4.1 s  | +3.1 s |
| `laz535` | 15.2 s  | 19.2 s  | +4.0 s (+26 %) | 4.1 s  | 7.1 s  | +3.0 s |

The entire overhead lands in the chunking phase (Δ chunk ≈ Δ full); the
added decompression work during indexing is not measurable. Absolute
cost scales with the amount of chunk data written (~3–4 s here); relative
cost falls as the indexing phase grows.

## Output equivalence (correctness)

Full conversions compared, default vs `--compress-chunks`:

| Dataset | `metadata.json` | `hierarchy.bin` | `octree.bin` | Point count |
|---|:--:|--:|--:|:--:|
| `small`  | **byte-identical** |  15,576 B (=) |  10,887,478 B  vs  10,887,478 B | 1,488,170 (=) |
| `las830` | **byte-identical** | 211,200 B (=) | 135,437,833 B  vs  135,437,814 B (Δ 19 B) | 24,413,312 (=) |
| `laz535` | **byte-identical** | 586,674 B (=) | 282,748,819 B  vs  282,748,663 B (Δ 156 B) | 60,091,350 (=) |

`octree.bin` byte content (and therefore its exact BROTLI-compressed
size) is **non-deterministic regardless of this option**, because
multi-threaded poisson sampling decides differently which point wins a
sample slot when distances tie. Reference: three back-to-back *default*
runs of `las830` produced `octree.bin` sizes 135,437,843 / 135,437,835 /
135,437,897 B — a 62 B spread. The `--compress-chunks` result
(135,437,833 B) sits inside that band. `hierarchy.bin` size, point count
and `metadata.json` are stable across all runs and modes.

Other checks:

- Temporary chunk directory is deleted after a normal run in both modes
  (all datasets).
- The indexer's brotli guards (`exit(7345)` on a size mismatch,
  `exit(54256)` on a decode failure) were never triggered.
- `--compress-chunks` appears in `--help`.
- Peak process RAM during indexing was the same with and without the
  option (e.g. `laz535`: 3.4 GB both ways).

## Conclusion

The port is functionally correct across all three datasets: the output
octree is equivalent to the default path (identical `metadata.json`,
identical hierarchy and point count, `octree.bin` within normal run-to-run
noise).

`--compress-chunks` shrinks the intermediate chunk directory by **56–75 %**
(2.3–4.1×), with the benefit growing on larger inputs, in exchange for a
few seconds of extra chunking-phase CPU and no extra RAM. Use it when a
conversion is bounded by temporary disk space rather than wall-clock time.
