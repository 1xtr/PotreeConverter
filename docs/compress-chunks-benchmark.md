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

Goal: lower the peak temporary disk footprint of a conversion. Cost:
extra CPU in the chunking phase.

## Test environment

| | |
|---|---|
| Build | MSVC 14.44 (VS Build Tools 2022), Windows SDK 10.0.26100, Release, static CRT |
| OS / CPU | Windows 11, 32 logical threads |
| Storage | local NVMe SSD |
| Encoding | `--encoding BROTLI` (octree output) in every run |
| Binary | `build-win-msvc/PotreeConverter.exe` at commit `1464752` |

## Input

| | |
|---|---|
| File | `viscan-processing-BDCB589B-3D49-49B6-BF63-9F015EE8AA7B.laz` |
| Size on disk | 14,420,746 bytes (13.75 MiB) |
| Points | 1,488,170 |
| Input files | 1 |
| Output attributes | position, intensity, return number, number of returns, classification, scan angle rank, user data, point source id, gps-time, rgb (10 attributes) |
| Sampling | poisson |
| Chunk method | LASZIP |

## Intermediate chunk size

Measured by stopping after the chunking phase (`--no-indexing --keep-chunks`)
and summing the chunk directory.

| Mode | Chunk dir size | Files | Δ vs uncompressed |
|---|--:|--:|--:|
| default (`.bin`) | 40,190,660 B (38.33 MiB) | 44 | — |
| `--compress-chunks` (`.br`) | 17,599,838 B (16.78 MiB) | 44 | **−56.2 %** |

Compressed chunks are **2.28× smaller**; compression ratio 0.438.

## Timing

Wall-clock, 3 runs each, `--chunk-dir` pointed at a fresh directory per run.

| Scenario | Run 1 | Run 2 | Run 3 | Mean | Δ |
|---|--:|--:|--:|--:|--:|
| Full conversion, default | 2.05 s | 2.04 s | 2.07 s | **2.05 s** | — |
| Full conversion, `--compress-chunks` | 3.06 s | 3.07 s | 3.07 s | **3.07 s** | **+1.0 s (+49 %)** |
| Chunk phase only, default | 1.05 s | 1.06 s | 1.05 s | **1.05 s** | — |
| Chunk phase only, `--compress-chunks` | 2.06 s | 2.06 s | 2.06 s | **2.06 s** | **+1.0 s (+96 %)** |

The whole overhead lands in the chunking phase (chunk-phase Δ ≈ full-run Δ);
the added decompression work in the indexing phase is not measurable on
this dataset. On this small, fully cached input the relative cost is high;
on large datasets where the chunk directory does not fit in RAM/page cache
the disk-space saving is the point and the relative CPU cost shrinks.

## Output equivalence (correctness)

Full conversions compared, default vs `--compress-chunks`:

| Artifact | default | `--compress-chunks` | Equal |
|---|--:|--:|:--:|
| `metadata.json` | 3,456 B | 3,456 B | **yes, byte-identical** |
| `octree.bin` | 10,887,478 B | 10,887,478 B | yes (size; bytes differ only by the usual multi-threaded sampling non-determinism, same as two default runs) |
| `hierarchy.bin` | 15,576 B | 15,576 B | yes (size) |
| Point count | 1,488,170 | 1,488,170 | **yes** |

Other checks:

- `metadata.json` written into the chunk directory is identical in both
  modes (it is never compressed).
- Temporary chunk directory is deleted after a normal run in both modes.
- The indexer's brotli size-consistency guards (`exit(7345)` on a
  size mismatch, `exit(54256)` on a decode failure) were never triggered.
- `--compress-chunks` appears in `--help`.

## Conclusion

The port is functionally correct: `--compress-chunks` cuts peak temporary
chunk disk usage by ~56 % on this dataset and produces an octree
equivalent to the default path, at a cost of roughly +1 s of chunk-phase
CPU here. Recommended for conversions that are constrained by temporary
disk space rather than CPU time.
