# `.mkr` Stream Format

This document describes the format used by the original `mkr.exe` and the C89
reconstruction in `mkr.c`.

There is no file header, magic string, version field, checksum, or explicit
file length. A `.mkr` file is a single arithmetic-coded byte stream followed by
an encoder flush. Its decoded symbol stream itself contains:

1. an RLE-encoded stream of MTF indices,
2. terminated by symbol `256` (EOF),
3. with model updates synchronized between encoder and decoder.

## 1. Overall coding pipeline

Encoder:

```text
plaintext bytes
    -> Move-To-Front (MTF) indices
    -> Run-Length Encoding (RLE) bytes
    -> adaptive arithmetic/range coder
    -> .mkr file
```

Decoder reverses this:

```text
.mkr file
    -> adaptive range decoder
    -> RLE decoder (produces MTF indices)
    -> inverse MTF
    -> plaintext bytes
```

All arithmetic is byte-oriented. There are no multibyte file-level length
fields.

Important consequence: the RLE stage has multiple valid token encodings that
decode to the same MTF index sequence. The decoder accepts any valid sequence,
so an encoder may change RLE tokenisation without changing the format. It must
however update the adaptive arithmetic model on the exact RLE symbols it emits,
because the decoder updates its model on the exact RLE symbols it receives.

## 2. Arithmetic/range coder

The coder uses 32-bit unsigned state and a fixed 12-bit probability scale:

```text
TOTAL = 1 << 12 = 4096
```

The model has 257 symbols:

- symbols `0..255`: byte symbols from the RLE stage
- symbol `256`: end-of-stream marker

### 2.1 Encoder state and initialization

```text
low       = 0
range     = 0x80000000
cache     = 0
pending   = 0
outcount  = 0
```

### 2.2 Encoding a symbol

For a symbol with cumulative frequency `cum` and frequency `freq`:

```text
unit = range >> 12
low += cum * unit
if ((cum + freq) >> 12) != 0:
    range = range - cum * unit
else:
    range = freq * unit
```

Renormalization is performed before each symbol and during flush:

```text
while range <= 0x800000:
    if low < 0x7F800000:
        emit(cache)
        emit pending copies of 0xFF
        cache = low >> 23
    else if (low & 0x80000000) != 0:
        emit(cache + 1)
        emit pending copies of 0x00
        cache = low >> 23
    else:
        pending += 1
    range = (range << 8) & 0xFFFFFFFF
    low = ((low & 0x007FFFFF) << 8) & 0xFFFFFFFF
    outcount += 1
```

### 2.3 End-of-stream flush

After encoding EOF symbol `256` (without calling the model update for EOF), the
encoder flushes:

```text
renormalize
v3 = low & 0x7FFFFF
v4 = ((outcount + 5) >> 1) & 0x7FFFFF
outcount += 5

if v3 >= v4:
    v5 = (low >> 23) + 1
else:
    v5 = low >> 23

if v5 <= 0xFF:
    emit(cache)
    emit pending copies of 0xFF
else:
    emit(cache + 1)
    emit pending copies of 0x00

emit(v5 & 0xFF)
emit((outcount >> 16) & 0xFF)
emit((outcount >> 8) & 0xFF)
emit(outcount & 0xFF)
```

The final three bytes are part of the byte stream output by the original
encoder (a three-byte big-endian representation of `outcount` after the `+5`
adjustment). The decoder does not separately parse them; it simply consumes
bytes through the arithmetic decoder and stops when symbol `256` is decoded.

### 2.4 Decoder initialization and decoding

Initialization reads the first two bytes:

- The first byte is read and checked; if it is `0xFF` (or reading fails), the
  original initialization routine returns `-1`.
- The second byte becomes the initial partial code value; if the stream ends
  there, the missing byte is treated as `0xFF`.

```text
last_byte = second_byte
code      = (second_byte & 0xFF) >> 1
range     = 0x80
```

Renormalization:

```text
while range <= 0x800000:
    code = (((code << 1) | (last_byte & 1)) << 7) & 0xFFFFFFFF
    if next input byte exists:
        b = next byte
    else:
        b = 0xFF
    last_byte = b
    code |= (b >> 1)
    range = (range << 8) & 0xFFFFFFFF
```

To decode a symbol value:

```text
renormalize
div    = range >> 12
value  = code / div
if (value >> 12) != 0:
    value = 0xFFF
```

The model is queried for the symbol containing `value` in
`[cum[symbol], cum[symbol] + freq[symbol])`.

After decoding a symbol:

```text
code -= cum * div
if (cum + freq) >= 4096:
    range = range - cum * div
else:
    range = freq * div
```

The EOF symbol `256` terminates decoding. It updates the arithmetic decoder
state and renormalizes, but does not call the model update for symbol 256.

## 3. Adaptive probability model

The model is a 257-symbol adaptive frequency model. The decoder and encoder
start with the same initial frequency table.

Initial frequencies:

- symbols `0..125`: `24`
- symbol `126`: `23`
- symbols `127..254`: `8`
- symbol `255`: `24`
- symbol `256` (EOF): `1`

Sum = `4096`.

### 3.1 Coding probabilities

The coder uses the cumulative array `cum[0..257]`:

```text
cum[0]   = 0
cum[257] = 4096
freq[i]  = cum[i+1] - cum[i]
```

At startup, `cum` is built from the initial frequency table.

A separate `freq[]` array is updated while symbols are encoded/decoded and is
folded back into `cum[]` when the model rescales.

### 3.2 Model parameters and update

Parameters:

```text
step      = 18                 ((257 | 0x20) >> 4)
max_step  = 0                  (original field was effectively zero)
remainder = 0
increment
countdown
```

After initializing `freq[]` to the initial table, the model performs one full
recalculation to prepare `cum[]` and the update schedule.

On each non-EOF symbol update:

```text
if countdown <= 0:
    recalc()
countdown -= 1
freq[symbol] = (freq[symbol] + increment) & 0xFFFF
```

`recalc()`:

```text
if remainder != 0:
    countdown = remainder
    remainder = 0
    increment += 1
    return

/* Full recalculation */
total = cum[257]                    /* 4096 */
sum_new = 0

for i = 0 .. 256:
    old = freq[i]
    cum[i] = prefix sum of old freq[0..i-1]   /* cum[0] = 0 */
    new = (old | 2) >> 1
    freq[i] = new
    sum_new += new

missing = total - sum_new
increment = missing / step
remainder = missing % step
countdown = step - (missing % step)
```

The updated `cum[]` therefore reflects the frequencies from before halving,
while `freq[]` holds the halved values used to accumulate the next interval's
updates.

`max_step` handling in the original code would allow `step` to double up to
`max_step` when `step < max_step`, but the effective original value is zero,
so `step` stays `18`.

### 3.3 Decoder symbol lookup

The original decoder maintains a 129-entry bucket table rebuilt after each
full recalculation and then binary-searches within a bucket. This is an
optimization; mathematically it is equivalent to finding the unique symbol `i`
with:

```text
cum[i] <= value < cum[i+1]
```

The reconstruction uses binary search directly over `cum[0..257]`.

## 4. Move-To-Front (MTF) transform

The MTF stage operates on a 256-byte table initialized to:

```text
table[0..255] = 0, 1, 2, ..., 255
```

### Encoding a plaintext byte `b`

Find the index `i` such that `table[i] == b`. Emit `i` (a byte in `0..255`),
then move `table[i]` to the front (`table[0]`), shifting the preceding entries
right.

### Decoding an index byte `i`

Output `table[i]`, then move `table[i]` to the front in the same way.

The MTF output/input byte stream is the input/output of the RLE stage.

## 5. RLE stage

The RLE stage sits between MTF and the arithmetic coder. Its symbols are bytes
in `0..255`.

State held by the decoder:

```text
last    : most recently emitted literal byte
escaped : whether a 0xFF marker has just been read
repeat  : remaining additional copies to emit
```

### 5.1 Literal bytes

A byte `X` where `X != 0xFF` is emitted directly as a literal and becomes the
new `last`.

Because `0xFF` is the special marker, a literal `0xFF` is encoded as two bytes:

```text
FF 00
```

which emits one literal `0xFF` and sets `last = 0xFF`.

### 5.2 Run tokens (`0xFF` escaped markers)

After reading a `0xFF` marker byte:

- `00` means literal `0xFF` as described above.
- A following byte `c` in `0x01..0x7F` means:
  - additional copies = `c + 1`
  - total run length including the preceding literal = `c + 2` (range 3..129)

- A following byte `c` in `0x80..0xBF` plus one byte `d` means:
  - value = `((c & 0x3F) << 8) | d`
  - additional copies = `value + 129`
  - total run length including the preceding literal = `value + 130`
    (range 130..16513)

- A following byte `c` in `0xC0..0xFF` plus three bytes `d1 d2 d3` means:
  - value = `((c & 0x3F) << 24) | (d1 << 16) | (d2 << 8) | d3`
  - additional copies = `value + 16513`
  - total run length including the preceding literal = `value + 16514`
    (range 16514..1073758337, i.e. up to `0x40004081`)

Every run token repeats the current `last` byte. A new literal updates `last`.
Multiple run tokens may follow one another without another literal; in that
case they continue repeating the same `last`.

Runs of length 1 or 2 must be emitted as literals because the smallest run
token represents 2 additional copies after the preceding literal (total run
length 3).

### 5.3 Encoder tokenisation freedom

The decoder does not require the greedy original tokenisation. For the same
MTF byte sequence, an encoder may emit:

- all bytes as literals,
- original-style literal + run token for runs of length >= 3,
- hybrid choices,
- split long runs using multiple markers, etc.

For example:

```text
AAA              -> literal A, marker FF, length 01
FF               -> FF 00
FF FF FF         -> FF 00 FF 01
```

The original encoder always used run tokens for maximal runs of length >= 3
and used literal pairs for length-2 runs. The reconstruction improves ratio by
choosing adaptively between literal runs and run tokens; the resulting file
remains readable by both the original decoder and this decoder.

## 6. Decoder termination and compatibility summary

1. Initialize the adaptive model with the 257-symbol initial table.
2. Read initial arithmetic decoder state from the first two bytes.
3. Repeatedly decode arithmetic symbols until symbol `256`.
4. Feed decoded byte symbols to the RLE decoder.
5. Feed RLE output to inverse MTF.
6. Write plaintext bytes.

Compatibility constraints for any compatible encoder:

- Use the fixed 257-symbol model, 12-bit cumulative scale, and update schedule.
- Encode EOF as symbol `256` after flushing the RLE stream.
- Do not update the model for the EOF symbol.
- Encode the MTF index stream using valid RLE tokens.
- Escape literal `0xFF` as `FF 00`; keep single-run lengths within the
  representable maximum (split longer runs if necessary).
- Do not add a new header or reinterpret the byte stream.

No new file type or header is required or produced.
