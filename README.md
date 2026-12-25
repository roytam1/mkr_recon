# mkr

C89 reconstruction of the Windows utility `mkr.exe` (timestamped 2001), an
adaptive compressor/decompressor for single files.

The source is self-contained in [`mkr.c`](mkr.c). It reproduces the original
program's command-line behavior and `.mkr` stream format.

## Repository contents

| File | Description |
|---|---|
| `mkr.c` | Reconstructed C89 implementation |
| `FORMAT.md` | Description of the `.mkr` stream format |
| `mkr.exe` | Original reference binary |
| `mkr.exe.lst` | IDA disassembly listing of the original binary |
| `mkr.exe.c` | Hex-Rays decompilation of the original binary |

## Building

With GCC/MinGW:

```sh
gcc -std=c89 -O2 -Wall -Wextra -o mkr mkr.c
```

With MSVC6 (from a command prompt after running `VCVARS32.BAT`):

```bat
cl /nologo /W3 /TC /O2 /Fe:mkr_rebuilt.exe mkr.c
```

The source avoids C99-specific syntax and compiles cleanly as strict C89.

## Usage

```text
--usage--
encode : c [filename]
decode : x [encoded file name]
```

- `mkr c filename` or `mkr a filename`
  - Packs `filename` to `filename.mkr`.
- `mkr x file.mkr` or `mkr e file.mkr`
  - Unpacks `file.mkr` to `file`.
  - If the input name ends in `.mkr` (case-insensitive), that suffix is
    stripped.
  - Otherwise `.decoded` is appended to the input name.

The original program overwrites the derived output path directly; for example,
`mkr x data.txt.mkr` overwrites the existing `data.txt`. Be careful when
unpacking files.

## Compatibility

- The decoder reads `.mkr` files produced by the original `mkr.exe`.
- Streams produced by this encoder are accepted and decoded by the original
  `mkr.exe`.
- No new file header, file type, container, or format extension is introduced.
- The adaptive model state and arithmetic coder are synchronized with the
  symbol stream actually encoded, so different valid RLE token choices remain
  compatible with the original decoder.

The encoder is not required to produce byte-identical output to the original
encoder: the format permits equivalent RLE tokenisations, and this
implementation chooses them adaptively to improve compression ratio.

## Implementation notes

The pipeline is:

```text
input bytes -> MTF encode -> RLE encode -> adaptive range encode -> .mkr
.mkr bytes -> adaptive range decode -> RLE decode -> MTF decode -> output
```

Performance-oriented changes over a literal port:

- 64 KB buffered file reads/writes instead of per-byte stdio calls.
- MTF list updates using an inline search and `memmove`.
- Model lookup by binary search over cumulative frequencies instead of
  rebuilding a bucket lookup table every model rescale.
- Forward single-pass model rescale loop.
- Adaptive RLE token selection: repeated literals are used when the adaptive
  arithmetic model handles them better, while run tokens are used for longer
  runs. This is the main compression-ratio optimization and remains inside the
  existing format.

Measured ratio improvements over the original-style greedy RLE tokenisation
on representative test data:

| Input | Original-style RLE | Adaptive RLE |
|---|---:|---:|
| text, 5.6 MB | 2,203,778 | 1,915,656 |
| mixed runs, 8 MB | 273,266 | 225,625 |
| synthetic runs, 2 MB | 49,037 | 47,400 |
| zeros, 8 MB | 12 | 12 |
| long runs, 20 MB | 81,280 | 81,280 |
| random, 4 MB | 5,476,958 | 5,476,982 |

See [`FORMAT.md`](FORMAT.md) for the stream format details.
