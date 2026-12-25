/* Reconstruction of mkr.exe in C89. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

#define IOBUF_SIZE 65536

typedef struct BufReader {
    FILE *f;
    size_t pos;
    size_t len;
    u8 buf[IOBUF_SIZE];
} BufReader;

typedef struct BufWriter {
    FILE *f;
    size_t len;
    u8 buf[IOBUF_SIZE];
} BufWriter;

static void br_init(BufReader *b, FILE *f)
{
    b->f = f;
    b->pos = 0;
    b->len = 0;
}

static int br_getc(BufReader *b)
{
    if (b->pos >= b->len) {
        b->len = fread(b->buf, 1, IOBUF_SIZE, b->f);
        b->pos = 0;
        if (b->len == 0)
            return -1;
    }
    return (int)b->buf[b->pos++];
}

static void bw_init(BufWriter *w, FILE *f)
{
    w->f = f;
    w->len = 0;
}

static void bw_putc(BufWriter *w, u8 c)
{
    if (w->len == IOBUF_SIZE) {
        fwrite(w->buf, 1, IOBUF_SIZE, w->f);
        w->len = 0;
    }
    w->buf[w->len++] = c;
}

static void bw_flush(BufWriter *w)
{
    if (w->len != 0) {
        fwrite(w->buf, 1, w->len, w->f);
        w->len = 0;
    }
}

static const u16 initial_freq[257] = {
    24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24,
    24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24,
    24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24,
    24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24,
    24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24,
    24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24,
    24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24,
    24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 23, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 24,
    1
};

/* ------------------------------------------------------------------ */
/* Adaptive model                                                      */
/* ------------------------------------------------------------------ */

typedef struct Model {
    int nsym;
    int countdown;
    int remainder;
    int step;
    int max_step;
    int increment;
    int shift;
    u16 *cum;
    u16 *freq;
    u16 *table;
} Model;

static int model_recalc(Model *m)
{
    int result;

    result = m->remainder;
    if (result != 0) {
        int v3;
        v3 = m->increment;
        m->countdown = result;
        m->remainder = 0;
        m->increment = v3 + 1;
        return result;
    } else {
        int v4, v5, v6;
        int total, v14, v15;
        u16 *cum, *freq;
        int i, n, sum, sumnew, f;

        v4 = m->step;
        v5 = m->max_step;
        if (v4 < v5) {
            v6 = 2 * v4;
            m->step = v6;
            if (v6 > v5)
                m->step = v5;
        }

        total = (int)m->cum[m->nsym];
        cum = m->cum;
        freq = m->freq;
        n = m->nsym;
        sum = 0;
        sumnew = 0;
        for (i = 0; i < n; ++i) {
            f = (int)freq[i];
            cum[i] = (u16)sum;
            sum += f;
            f = (f | 2) >> 1;
            freq[i] = (u16)f;
            sumnew += f;
        }

        v14 = total - sumnew;
        v15 = m->step;
        m->increment = v14 / v15;
        m->remainder = v14 % v15;
        m->countdown = v15 - (v14 % v15);
        return 0;
    }
}

static void model_init_freq(Model *m, const u16 *init)
{
    int i, n, total, q, r;

    n = m->nsym;
    m->remainder = 0;
    m->step = (n | 0x20) >> 4;

    if (init != NULL) {
        for (i = 0; i < n; ++i)
            m->freq[i] = init[i];
    } else {
        total = (int)m->cum[n];
        q = total / n;
        r = total % n;
        i = 0;
        while (i < r) {
            m->freq[i] = (u16)(q + 1);
            ++i;
        }
        while (i < n) {
            m->freq[i] = (u16)q;
            ++i;
        }
    }
    model_recalc(m);
}

static Model *model_create(int flag, int nsym, int bits, const u16 *init)
{
    Model *m;

    (void)flag;
    m = (Model *)malloc(sizeof(Model));
    if (m == NULL)
        return NULL;

    /* The original copied an uninitialised field here.  Fresh heap memory
       is zero, so the effective initial limit is zero. */
    m->max_step = 0;
    m->nsym = nsym;
    m->shift = bits - 7;
    if (m->shift < 0)
        m->shift = 0;

    m->cum = (u16 *)malloc((size_t)(2 * nsym + 2));
    m->freq = (u16 *)malloc((size_t)(2 * nsym + 2));

    m->cum[nsym] = (u16)(1u << bits);
    m->cum[0] = 0;

    m->table = NULL;

    model_init_freq(m, init);
    return m;
}

static void model_free(Model *m)
{
    if (m == NULL)
        return;
    free(m->cum);
    free(m->freq);
    if (m->table != NULL)
        free(m->table);
    free(m);
}

static void model_freq(Model *m, int sym, int *cum_out, int *freq_out)
{
    int c, next;
    c = (int)m->cum[sym];
    *cum_out = c;
    next = (int)m->cum[sym + 1];
    *freq_out = next - c;
}

static u16 model_find(Model *m, u32 value)
{
    int lo, hi;

    lo = 0;
    hi = m->nsym;
    while (lo + 1 < hi) {
        int mid;
        mid = (lo + hi) >> 1;
        if ((int)value >= (int)m->cum[mid])
            lo = mid;
        else
            hi = mid;
    }
    return (u16)lo;
}

static void model_update(Model *m, int sym)
{
    if (m->countdown <= 0)
        model_recalc(m);
    --m->countdown;
    m->freq[sym] = (u16)(m->freq[sym] + (u16)m->increment);
}

/* ------------------------------------------------------------------ */
/* Range encoder                                                       */
/* ------------------------------------------------------------------ */

typedef struct Encoder {
    u32 low;
    u32 range;
    int pending;
    u8 cache;
    int outcount;
} Encoder;

static void encoder_putbyte(BufWriter *out, u8 b)
{
    bw_putc(out, b);
}

static void encoder_renorm(Encoder *e, BufWriter *out)
{
    while (e->range <= 0x800000u) {
        u32 low;
        low = e->low;
        if (low < 0x7F800000u) {
            encoder_putbyte(out, e->cache);
            while (e->pending != 0) {
                encoder_putbyte(out, 0xFF);
                --e->pending;
            }
            e->cache = (u8)(low >> 23);
        } else if ((low & 0x80000000u) != 0) {
            encoder_putbyte(out, (u8)(e->cache + 1));
            while (e->pending != 0) {
                encoder_putbyte(out, 0x00);
                --e->pending;
            }
            e->cache = (u8)(low >> 23);
        } else {
            ++e->pending;
        }
        e->range <<= 8;
        e->low = (low & 0x7FFFFFu) << 8;
        ++e->outcount;
    }
}

static void encoder_put(Encoder *e, BufWriter *out, int cum, int freq, int bits)
{
    u32 range, unit, prod;

    encoder_renorm(e, out);
    range = e->range;
    unit = range >> bits;
    prod = (u32)cum * unit;
    e->low += prod;
    if (((u32)(cum + freq) >> bits) != 0)
        e->range = range - prod;
    else
        e->range = (u32)freq * unit;
}

static int encoder_flush(Encoder *e, BufWriter *out)
{
    u32 low, v3, v4, v5;

    encoder_renorm(e, out);
    low = e->low;
    v3 = low & 0x7FFFFFu;
    v4 = ((u32)(e->outcount + 5) >> 1) & 0x7FFFFFu;
    e->outcount += 5;
    if (v3 >= v4)
        v5 = (low >> 23) + 1;
    else
        v5 = low >> 23;

    if (v5 <= 0xFFu) {
        encoder_putbyte(out, e->cache);
        while (e->pending != 0) {
            encoder_putbyte(out, 0xFF);
            --e->pending;
        }
    } else {
        encoder_putbyte(out, (u8)(e->cache + 1));
        while (e->pending != 0) {
            encoder_putbyte(out, 0x00);
            --e->pending;
        }
    }

    encoder_putbyte(out, (u8)v5);
    encoder_putbyte(out, (u8)((u32)e->outcount >> 16));
    encoder_putbyte(out, (u8)((u32)e->outcount >> 8));
    encoder_putbyte(out, (u8)((u32)e->outcount & 0xFFu));
    return e->outcount;
}

static void encoder_init(Encoder *e, u8 cache, int outcount)
{
    e->low = 0;
    e->range = 0x80000000u;
    e->cache = cache;
    e->pending = 0;
    e->outcount = outcount;
}

/* ------------------------------------------------------------------ */
/* Range decoder                                                       */
/* ------------------------------------------------------------------ */

typedef struct Decoder {
    u32 code;
    u32 range;
    u32 div;
    u8 last;
    BufReader *in;
} Decoder;

static int decoder_readbyte(Decoder *d)
{
    return br_getc(d->in);
}

static void decoder_renorm(Decoder *d)
{
    while (d->range <= 0x800000u) {
        u32 code, newcode;
        int b;

        code = d->code;
        newcode = (((code << 1) | (u32)(d->last & 1u)) << 7);
        b = decoder_readbyte(d);
        if (b < 0)
            b = 0xFF;
        d->range = d->range << 8;
        d->last = (u8)b;
        d->code = newcode | ((u32)b >> 1);
    }
}

static int decoder_init(Decoder *d, BufReader *in)
{
    int b1, b2;

    d->in = in;
    d->code = 0;
    d->range = 0;
    d->div = 0;
    d->last = 0;

    b1 = decoder_readbyte(d);
    if (b1 < 0)
        return -1;
    if ((b1 & 0xFF) == 0xFF)
        return -1;
    b2 = decoder_readbyte(d);
    if (b2 < 0)
        b2 = 0xFF;
    d->last = (u8)b2;
    d->code = ((u32)(b2 & 0xFF)) >> 1;
    d->range = 0x80u;
    return b1;
}

static u32 decoder_value(Decoder *d, int bits)
{
    u32 v3, res;

    decoder_renorm(d);
    v3 = d->range >> bits;
    res = d->code / v3;
    d->div = v3;
    if ((res >> bits) != 0)
        return (1u << bits) - 1u;
    return res;
}

static void decoder_update(Decoder *d, int cum, int freq, u32 total)
{
    u32 prod;
    prod = (u32)cum * d->div;
    d->code -= prod;
    if ((u32)(cum + freq) >= total)
        d->range = d->range - prod;
    else
        d->range = (u32)freq * d->div;
}

/* ------------------------------------------------------------------ */
/* MTF transforms                                                      */
/* ------------------------------------------------------------------ */

typedef struct MtfState {
    u8 table[256];
} MtfState;

static void mtf_init(MtfState *m)
{
    int i;
    for (i = 0; i < 256; ++i)
        m->table[i] = (u8)i;
}

static u8 mtf_encode_byte(MtfState *m, u8 b)
{
    int idx;
    u8 val;

    idx = 0;
    if (m->table[0] != b) {
        do {
            ++idx;
        } while (m->table[idx] != b);
    }
    val = m->table[idx];
    if (idx != 0) {
        memmove(m->table + 1, m->table, (size_t)idx);
        m->table[0] = val;
    }
    return (u8)idx;
}

static u8 mtf_decode_byte(MtfState *m, u8 idx)
{
    u8 val;

    val = m->table[idx];
    if (idx != 0) {
        memmove(m->table + 1, m->table, (size_t)idx);
        m->table[0] = val;
    }
    return val;
}

/* ------------------------------------------------------------------ */
/* Arithmetic writer sink (also the model for arithmetic coding)       */
/* ------------------------------------------------------------------ */

typedef struct ArithWriter {
    Encoder enc;
    Model *model;
    BufWriter *out;
} ArithWriter;

static void writer_put(ArithWriter *w, u8 b)
{
    int cum, freq;
    model_freq(w->model, (int)b, &cum, &freq);
    encoder_put(&w->enc, w->out, cum, freq, 12);
    model_update(w->model, (int)b);
}

/* ------------------------------------------------------------------ */
/* RLE encoder                                                         */
/* ------------------------------------------------------------------ */

typedef struct RleEncoder {
    ArithWriter *sink;
    u8 last;
    int count;
    u32 zero_bytes;
    u32 zero_runs;
} RleEncoder;

static void rle_enc_byte_raw(RleEncoder *r, u8 b)
{
    writer_put(r->sink, b);
}

static void rle_enc_literal(RleEncoder *r, u8 b)
{
    rle_enc_byte_raw(r, b);
    if (b == 0xFF)
        rle_enc_byte_raw(r, 0x00);
}

static void rle_enc_length(RleEncoder *r, int count)
{
    if (count > 0x81) {
        if (count > 0x4081) {
            u32 v;
            v = (u32)count - 16514u;
            rle_enc_byte_raw(r, (u8)(((v >> 24) & 0x3Fu) | 0xC0u));
            rle_enc_byte_raw(r, (u8)(v >> 16));
            rle_enc_byte_raw(r, (u8)(v >> 8));
        } else {
            rle_enc_byte_raw(r, (u8)((((u32)count - 130u) >> 8) | 0x80u));
        }
        rle_enc_byte_raw(r, (u8)((u8)count + 126u));
    } else {
        rle_enc_byte_raw(r, (u8)(count - 2));
    }
}

/* Both literal bytes and run tokens decode to the same MTF index stream.
   Repeated literals adapt well in the arithmetic model, while run tokens
   are better for long runs.  The zero-run average distinguishes the two
   regimes without changing the stream format. */
#define RLE_ZERO_AVG_THRESHOLD 170u
#define RLE_NONZERO_THRESHOLD 8
#define RLE_MAX_RUN 1073758337

static void rle_encode_token(RleEncoder *r, u8 b, int count)
{
    int chunk;

    rle_enc_literal(r, b);
    chunk = count;
    if (chunk > RLE_MAX_RUN)
        chunk = RLE_MAX_RUN;
    rle_enc_byte_raw(r, 0xFF);
    rle_enc_length(r, chunk);
    count -= chunk;

    while (count > 0) {
        int m;
        if (count == 1) {
            rle_enc_literal(r, b);
            count = 0;
        } else {
            m = count;
            if (m > RLE_MAX_RUN - 1)
                m = RLE_MAX_RUN - 1;
            rle_enc_byte_raw(r, 0xFF);
            rle_enc_length(r, m + 1);
            count -= m;
        }
    }
}

static void rle_encode_run(RleEncoder *r, u8 b, int count)
{
    int use_token;
    int i;

    if (count <= 0)
        return;

    use_token = 0;
    if (b == 0) {
        r->zero_bytes += (u32)count;
        ++r->zero_runs;
        if (count >= 3 &&
            r->zero_bytes / r->zero_runs >= RLE_ZERO_AVG_THRESHOLD)
            use_token = 1;
    } else {
        if (count >= RLE_NONZERO_THRESHOLD)
            use_token = 1;
    }

    if (use_token) {
        rle_encode_token(r, b, count);
    } else {
        for (i = 0; i < count; ++i)
            rle_enc_literal(r, b);
    }
}

static void rle_encode_byte(RleEncoder *r, u8 b)
{
    if (r->count == 0) {
        r->last = b;
        r->count = 1;
        return;
    }
    if (b == r->last) {
        if (r->count >= RLE_MAX_RUN) {
            rle_encode_run(r, r->last, r->count);
            r->last = b;
            r->count = 1;
        } else {
            ++r->count;
        }
        return;
    }
    rle_encode_run(r, r->last, r->count);
    r->last = b;
    r->count = 1;
}

static void rle_encode_flush(RleEncoder *r)
{
    if (r->count != 0)
        rle_encode_run(r, r->last, r->count);
    r->count = 0;
}

/* ------------------------------------------------------------------ */
/* Arithmetic decoded stream and RLE decoder                           */
/* ------------------------------------------------------------------ */

typedef struct DecStream {
    Decoder dec;
    Model *model;
} DecStream;

static int decstream_next(DecStream *s, u8 *out)
{
    u32 value;
    u16 sym;
    int cum, freq;

    value = decoder_value(&s->dec, 12);
    sym = model_find(s->model, value);
    if (sym == 256) {
        model_freq(s->model, 256, &cum, &freq);
        decoder_update(&s->dec, cum, freq, 0x1000u);
        decoder_renorm(&s->dec);
        return 0;
    }
    *out = (u8)sym;
    model_freq(s->model, (int)sym, &cum, &freq);
    decoder_update(&s->dec, cum, freq, 0x1000u);
    model_update(s->model, (int)sym);
    return 1;
}

typedef struct RleDecoder {
    DecStream *src;
    int escaped;
    u8 last;
    u32 repeat;
} RleDecoder;

static int rle_decode_next(RleDecoder *r, u8 *out)
{
    while (1) {
        u8 c;
        if (r->repeat != 0) {
            *out = r->last;
            --r->repeat;
            return 1;
        }
        if (!decstream_next(r->src, &c))
            return 0;
        if (!r->escaped) {
            if (c == 0xFF) {
                r->escaped = 1;
            } else {
                r->last = c;
                *out = c;
                return 1;
            }
        } else {
            if (c == 0) {
                r->last = 0xFF;
                r->escaped = 0;
                *out = 0xFF;
                return 1;
            }
            r->escaped = 0;
            if (c < 0x80) {
                r->repeat = (u32)c + 1u;
            } else if (c < 0xC0) {
                u8 d2;
                u32 v;
                if (!decstream_next(r->src, &d2))
                    d2 = 0;
                v = ((u32)(c - 0x80u) << 8) | (u32)d2;
                r->repeat = v + 129u;
            } else {
                u8 b2, b3, b4;
                u32 v;
                if (!decstream_next(r->src, &b2))
                    b2 = 0;
                if (!decstream_next(r->src, &b3))
                    b3 = 0;
                if (!decstream_next(r->src, &b4))
                    b4 = 0;
                v = ((u32)(c - 0xC0u) << 24) |
                    ((u32)b2 << 16) | ((u32)b3 << 8) | (u32)b4;
                r->repeat = v + 16513u;
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* File level encode/decode                                            */
/* ------------------------------------------------------------------ */

static void encode_file(const char *infile, const char *outfile)
{
    FILE *in;
    FILE *out;
    BufReader inbuf;
    BufWriter outbuf;
    Model *model;
    ArithWriter writer;
    RleEncoder rle;
    MtfState mtf;
    int ch;

    in = fopen(infile, "rb");
    if (in == NULL)
        return;
    out = fopen(outfile, "wb");
    if (out == NULL) {
        fclose(in);
        return;
    }

    br_init(&inbuf, in);
    bw_init(&outbuf, out);

    model = model_create(1, 257, 12, initial_freq);
    encoder_init(&writer.enc, 0, 0);
    writer.model = model;
    writer.out = &outbuf;

    rle.sink = &writer;
    rle.last = 0;
    rle.count = 0;
    rle.zero_bytes = 0;
    rle.zero_runs = 0;
    mtf_init(&mtf);

    while ((ch = br_getc(&inbuf)) >= 0) {
        u8 idx;
        idx = mtf_encode_byte(&mtf, (u8)ch);
        rle_encode_byte(&rle, idx);
    }

    rle_encode_flush(&rle);

    /* EOF symbol 256 */
    {
        int cum, freq;
        model_freq(model, 256, &cum, &freq);
        encoder_put(&writer.enc, &outbuf, cum, freq, 12);
    }
    encoder_flush(&writer.enc, &outbuf);
    bw_flush(&outbuf);

    model_free(model);
    fclose(in);
    fclose(out);
}

static void decode_file(const char *infile, const char *outfile)
{
    FILE *in;
    FILE *out;
    BufReader inbuf;
    BufWriter outbuf;
    Model *model;
    DecStream ds;
    RleDecoder rle;
    MtfState mtf;
    u8 idx, b;

    in = fopen(infile, "rb");
    if (in == NULL)
        return;
    out = fopen(outfile, "wb");
    if (out == NULL) {
        fclose(in);
        return;
    }

    br_init(&inbuf, in);
    bw_init(&outbuf, out);

    model = model_create(0, 257, 12, initial_freq);
    if (decoder_init(&ds.dec, &inbuf) < 0) {
        model_free(model);
        fclose(in);
        fclose(out);
        return;
    }
    ds.model = model;

    rle.src = &ds;
    rle.escaped = 0;
    rle.last = 0;
    rle.repeat = 0;
    mtf_init(&mtf);

    while (rle_decode_next(&rle, &idx)) {
        b = mtf_decode_byte(&mtf, idx);
        bw_putc(&outbuf, b);
    }
    bw_flush(&outbuf);

    model_free(model);
    fclose(in);
    fclose(out);
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    char filename[300];
    char *name;
    size_t len;

    if (argc == 3) {
        name = argv[2];
        strcpy(filename, name);
        len = strlen(filename);
        switch (argv[1][0]) {
        case 'a':
        case 'c':
            strcat(filename, ".mkr");
            encode_file(name, filename);
            break;
        case 'e':
        case 'x':
            if (len > 4 &&
                filename[len - 4] == '.' &&
                (filename[len - 3] == 'm' || filename[len - 3] == 'M') &&
                (filename[len - 2] == 'k' || filename[len - 2] == 'K') &&
                (filename[len - 1] == 'r' || filename[len - 1] == 'R')) {
                filename[len - 4] = '\0';
            } else {
                strcat(filename, ".decoded");
            }
            decode_file(name, filename);
            break;
        default:
            break;
        }
    } else {
        puts("--usage--");
        puts("encode : c [filename]");
        puts("decode : x [encoded file name]");
    }
    return 0;
}
