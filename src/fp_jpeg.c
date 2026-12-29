#include "fp_internal.h"

#include <stdlib.h>

/* ================= Fast SWAR JPEG Bitstream Reader ================= */

typedef struct {
  const uint8_t* ptr;
  const uint8_t* end;
  uint64_t       buf;
  int            nbits;
  int            hit_marker;
  uint8_t        marker;
} JpegBits;

static inline uint8_t clamp_u8(int v) {
  if (v < 0) return 0;
  if (v > 255) return 255;
  return (uint8_t)v;
}

static inline uint64_t load_be64(const uint8_t* p) {
  uint64_t v;
  memcpy(&v, p, 8);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
  return v;
#elif defined(__GNUC__) || defined(__clang__)
  return __builtin_bswap64(v);
#else
  return ((v & 0x00000000000000FFULL) << 56) |
         ((v & 0x000000000000FF00ULL) << 40) |
         ((v & 0x0000000000FF0000ULL) << 24) |
         ((v & 0x00000000FF000000ULL) << 8)  |
         ((v & 0x000000FF00000000ULL) >> 8)  |
         ((v & 0x0000FF0000000000ULL) >> 24) |
         ((v & 0x00FF000000000000ULL) >> 40) |
         ((v & 0xFF00000000000000ULL) >> 56);
#endif
}

static inline void jbits_init(JpegBits* b, const uint8_t* ptr, const uint8_t* end) {
  b->ptr = ptr;
  b->end = end;
  b->buf = 0;
  b->nbits = 0;
  b->hit_marker = 0;
  b->marker = 0;
}

static void jbits_refill_slow(JpegBits* b) {
  while (b->nbits <= 56) {
    if (b->hit_marker || b->ptr >= b->end) {
      b->nbits = 64; /* Pad tail with zero bits */
      return;
    }
    uint8_t byte = *b->ptr++;
    if (byte == 0xFFu) {
      if (b->ptr >= b->end) {
        b->hit_marker = 1;
        b->marker = 0xD9u;
        b->nbits = 64;
        return;
      }
      uint8_t next = *b->ptr++;
      if (next == 0x00u) {
        /* Stuffed 0xFF literal byte */
        b->buf |= (uint64_t)0xFFu << (56 - b->nbits);
        b->nbits += 8;
        continue;
      }
      /* Skip fill 0xFF bytes */
      while (next == 0xFFu && b->ptr < b->end) {
        next = *b->ptr++;
      }
      if (next == 0x00u) {
        b->buf |= (uint64_t)0xFFu << (56 - b->nbits);
        b->nbits += 8;
        continue;
      }
      /* Encountered a real marker: rewind to marker for outer handler */
      b->hit_marker = 1;
      b->marker = next;
      b->nbits = 64;
      return;
    }
    b->buf |= (uint64_t)byte << (56 - b->nbits);
    b->nbits += 8;
  }
}

static inline void jbits_refill(JpegBits* b) {
  if (!b->hit_marker && b->ptr + 8 <= b->end) {
    uint64_t w = load_be64(b->ptr);
    uint64_t x = ~w;
    uint64_t has_ff = (x - 0x0101010101010101ULL) & ~x & 0x8080808080808080ULL;
    if (has_ff == 0ULL) {
      int nbytes = (64 - b->nbits) >> 3;
      if (nbytes > 0) {
        b->buf |= (w >> b->nbits);
        b->ptr += nbytes;
        b->nbits += nbytes << 3;
      }
      return;
    }
  }
  jbits_refill_slow(b);
}

static inline int jbits_get(JpegBits* b, int n) {
  if (n == 0) return 0;
  if (b->nbits < n) jbits_refill(b);
  int val = (int)(b->buf >> (64 - n));
  b->buf <<= n;
  b->nbits -= n;
  return val;
}

static inline void jbits_skip(JpegBits* b, int n) {
  if (n == 0) return;
  if (b->nbits < n) jbits_refill(b);
  b->buf <<= n;
  b->nbits -= n;
}

static inline int jbits_receive_extend(JpegBits* b, int s) {
  if (s == 0) return 0;
  if (b->nbits < s) jbits_refill(b);
  int v = (int)(b->buf >> (64 - s));
  b->buf <<= s;
  b->nbits -= s;
  int threshold = 1 << (s - 1);
  if (v < threshold) {
    v += (int)((~0u << s) + 1u);
  }
  return v;
}

/* ================= Fast 9-bit Huffman + 12-bit Double-Symbol AC-Skip Automaton ================= */

#define JHUFF_FAST_BITS  9
#define JHUFF_FAST_SIZE  (1 << JHUFF_FAST_BITS)
#define JHUFF_SKIP2_BITS 12
#define JHUFF_SKIP2_SIZE (1 << JHUFF_SKIP2_BITS)

typedef struct {
  int      valid;
  uint16_t fast[JHUFF_FAST_SIZE];        /* (symbol << 5) | len, 0 if len > 9 */
  uint16_t skip_fast[JHUFF_FAST_SIZE];   /* Single-symbol AC skip: ((len + size) << 7) | k_adv */
  uint16_t skip2[JHUFF_SKIP2_SIZE];      /* Double-symbol AC skip (valid for k <= 47): (total_bits << 7) | total_k_adv */
  int32_t  maxcode[18];                  /* max code + 1 for bit length k (1..16) */
  int32_t  valoffset[18];                /* offset into values[] for bit length k */
  uint8_t  values[256];
} JpegHuff;

static int jhuff_build(JpegHuff* h, const uint8_t bits[17], const uint8_t* vals, int total_vals) {
  memset(h, 0, sizeof(*h));
  if (total_vals > 256) return 0;
  memcpy(h->values, vals, (size_t)total_vals);

  /* Temporary 12-bit single-symbol table to compose the 2-symbol automaton */
  uint8_t sym1_bits[JHUFF_SKIP2_SIZE];
  uint8_t sym1_kadv[JHUFF_SKIP2_SIZE];
  memset(sym1_bits, 0, sizeof(sym1_bits));
  memset(sym1_kadv, 0, sizeof(sym1_kadv));

  int32_t code = 0;
  int k = 0;
  for (int len = 1; len <= 16; ++len) {
    int count = bits[len];
    if (k + count > total_vals) return 0;
    h->valoffset[len] = k - code;
    if (len <= JHUFF_SKIP2_BITS) {
      int shift12 = JHUFF_SKIP2_BITS - len;
      int shift9 = JHUFF_FAST_BITS - len;
      for (int i = 0; i < count; ++i) {
        uint8_t sym = vals[k + i];
        int ac_size = sym & 0x0F;
        int k_adv = (sym == 0u) ? 64 : ((sym >> 4) + 1);
        int total_bits = len + ac_size;

        if (len <= JHUFF_FAST_BITS) {
          uint16_t entry = (uint16_t)(((uint16_t)sym << 5) | (uint16_t)len);
          uint16_t skip_entry = (total_bits <= 16)
              ? (uint16_t)(((uint16_t)total_bits << 7) | (uint16_t)k_adv)
              : 0u;
          int base9 = code << shift9;
          int span9 = 1 << shift9;
          if (base9 + span9 > JHUFF_FAST_SIZE) return 0;
          for (int f = 0; f < span9; ++f) {
            h->fast[base9 + f] = entry;
            h->skip_fast[base9 + f] = skip_entry;
          }
        }

        if (total_bits <= JHUFF_SKIP2_BITS) {
          int base12 = code << shift12;
          int span12 = 1 << shift12;
          if (base12 + span12 > JHUFF_SKIP2_SIZE) return 0;
          for (int f = 0; f < span12; ++f) {
            sym1_bits[base12 + f] = (uint8_t)total_bits;
            sym1_kadv[base12 + f] = (uint8_t)k_adv;
          }
        }
        code++;
      }
    } else {
      code += count;
    }
    k += count;
    h->maxcode[len] = code;
    code <<= 1;
  }

  /* Build 12-bit 2-symbol fused AC-skip automaton:
   * For every 12-bit window, if sym1 is non-EOB and remaining bits decode a complete sym2,
   * fuse BOTH symbols into ONE lookup & shift! */
  for (uint32_t w = 0; w < JHUFF_SKIP2_SIZE; ++w) {
    uint8_t b1 = sym1_bits[w];
    if (b1 == 0u) continue;
    uint8_t k1 = sym1_kadv[w];
    if (k1 >= 64u) {
      /* sym1 is EOB -> stop cleanly right after EOB */
      h->skip2[w] = (uint16_t)(((uint16_t)b1 << 7) | 64u);
      continue;
    }
    uint32_t rem = JHUFF_SKIP2_BITS - b1;
    uint32_t w2 = (w << b1) & (JHUFF_SKIP2_SIZE - 1u);
    uint8_t b2 = sym1_bits[w2];
    if (b2 > 0u && b2 <= rem) {
      uint8_t k2 = sym1_kadv[w2];
      uint16_t tot_b = (uint16_t)(b1 + b2);
      uint16_t tot_k = (k2 >= 64u) ? 64u : (uint16_t)(k1 + k2);
      h->skip2[w] = (uint16_t)((tot_b << 7) | tot_k);
    } else {
      h->skip2[w] = (uint16_t)(((uint16_t)b1 << 7) | (uint16_t)k1);
    }
  }

  h->valid = 1;
  return 1;
}

static inline int jhuff_decode(JpegBits* b, const JpegHuff* h) {
  if (b->nbits < 16) jbits_refill(b);
  uint32_t peek = (uint32_t)(b->buf >> (64 - JHUFF_FAST_BITS));
  uint16_t entry = h->fast[peek];
  if (entry != 0u) {
    int len = entry & 31;
    b->buf <<= len;
    b->nbits -= len;
    return entry >> 5;
  }
  /* Slow path: 11..16 bit code */
  uint32_t top16 = (uint32_t)(b->buf >> 48);
  for (int len = JHUFF_FAST_BITS + 1; len <= 16; ++len) {
    int32_t c = (int32_t)(top16 >> (16 - len));
    if (c < h->maxcode[len]) {
      b->buf <<= len;
      b->nbits -= len;
      int idx = h->valoffset[len] + c;
      if (idx < 0 || idx >= 256) return -1;
      return h->values[idx];
    }
  }
  return -1;
}

/* ================= Exact Integer 8x8 IDCT (for small JPEGs / full mode) ================= */

static const uint8_t kZigZag[64] = {
   0,  1,  8, 16,  9,  2,  3, 10,
  17, 24, 32, 25, 18, 11,  4,  5,
  12, 19, 26, 33, 40, 48, 41, 34,
  27, 20, 13,  6,  7, 14, 21, 28,
  35, 42, 49, 56, 57, 50, 43, 36,
  29, 22, 15, 23, 30, 37, 44, 51,
  58, 59, 52, 45, 38, 31, 39, 46,
  53, 60, 61, 54, 47, 55, 62, 63
};

#define IDCT_F2F(x) ((int)(((x) * 4096.0) + 0.5))

static void fp_idct_8x8(const int16_t in[64], uint8_t out[64]) {
  int tmp[64];

  /* Pass 1: columns */
  for (int i = 0; i < 8; ++i) {
    int s0 = in[i +  0], s1 = in[i +  8], s2 = in[i + 16], s3 = in[i + 24];
    int s4 = in[i + 32], s5 = in[i + 40], s6 = in[i + 48], s7 = in[i + 56];

    if (s1 == 0 && s2 == 0 && s3 == 0 && s4 == 0 && s5 == 0 && s6 == 0 && s7 == 0) {
      int dc = s0 * 4;
      tmp[i +  0] = dc; tmp[i +  8] = dc; tmp[i + 16] = dc; tmp[i + 24] = dc;
      tmp[i + 32] = dc; tmp[i + 40] = dc; tmp[i + 48] = dc; tmp[i + 56] = dc;
      continue;
    }

    int p2 = s2, p3 = s6;
    int p1 = (p2 + p3) * IDCT_F2F(0.5411961);
    int t2 = p1 + p3 * IDCT_F2F(-1.847759065);
    int t3 = p1 + p2 * IDCT_F2F(0.765366865);
    int t0 = (s0 + s4) * 4096;
    int t1 = (s0 - s4) * 4096;

    int x0 = t0 + t3 + 512;
    int x3 = t0 - t3 + 512;
    int x1 = t1 + t2 + 512;
    int x2 = t1 - t2 + 512;

    int r0 = s7, r1 = s5, r2 = s3, r3 = s1;
    int q1 = r0 + r3, q2 = r1 + r2, q3 = r0 + r2, q4 = r1 + r3;
    int q5 = (q3 + q4) * IDCT_F2F(1.175875602);

    r0 = r0 * IDCT_F2F(0.298631336);
    r1 = r1 * IDCT_F2F(2.053119869);
    r2 = r2 * IDCT_F2F(3.072711026);
    r3 = r3 * IDCT_F2F(1.501321110);
    q1 = q1 * IDCT_F2F(-0.899976223);
    q2 = q2 * IDCT_F2F(-2.562915447);
    q3 = q3 * IDCT_F2F(-1.961570560) + q5;
    q4 = q4 * IDCT_F2F(-0.390180644) + q5;

    r0 += q1 + q3;
    r1 += q2 + q4;
    r2 += q2 + q3;
    r3 += q1 + q4;

    tmp[i +  0] = (x0 + r3) >> 10;
    tmp[i + 56] = (x0 - r3) >> 10;
    tmp[i +  8] = (x1 + r2) >> 10;
    tmp[i + 48] = (x1 - r2) >> 10;
    tmp[i + 16] = (x2 + r1) >> 10;
    tmp[i + 40] = (x2 - r1) >> 10;
    tmp[i + 24] = (x3 + r0) >> 10;
    tmp[i + 32] = (x3 - r0) >> 10;
  }

  /* Pass 2: rows */
  for (int i = 0; i < 64; i += 8) {
    int s0 = tmp[i + 0], s1 = tmp[i + 1], s2 = tmp[i + 2], s3 = tmp[i + 3];
    int s4 = tmp[i + 4], s5 = tmp[i + 5], s6 = tmp[i + 6], s7 = tmp[i + 7];

    int p2 = s2, p3 = s6;
    int p1 = (p2 + p3) * IDCT_F2F(0.5411961);
    int t2 = p1 + p3 * IDCT_F2F(-1.847759065);
    int t3 = p1 + p2 * IDCT_F2F(0.765366865);
    int t0 = (s0 + s4) * 4096;
    int t1 = (s0 - s4) * 4096;

    int x0 = t0 + t3 + (128 << 17) + (1 << 16);
    int x3 = t0 - t3 + (128 << 17) + (1 << 16);
    int x1 = t1 + t2 + (128 << 17) + (1 << 16);
    int x2 = t1 - t2 + (128 << 17) + (1 << 16);

    int r0 = s7, r1 = s5, r2 = s3, r3 = s1;
    int q1 = r0 + r3, q2 = r1 + r2, q3 = r0 + r2, q4 = r1 + r3;
    int q5 = (q3 + q4) * IDCT_F2F(1.175875602);

    r0 = r0 * IDCT_F2F(0.298631336);
    r1 = r1 * IDCT_F2F(2.053119869);
    r2 = r2 * IDCT_F2F(3.072711026);
    r3 = r3 * IDCT_F2F(1.501321110);
    q1 = q1 * IDCT_F2F(-0.899976223);
    q2 = q2 * IDCT_F2F(-2.562915447);
    q3 = q3 * IDCT_F2F(-1.961570560) + q5;
    q4 = q4 * IDCT_F2F(-0.390180644) + q5;

    r0 += q1 + q3;
    r1 += q2 + q4;
    r2 += q2 + q3;
    r3 += q1 + q4;

    out[i + 0] = clamp_u8((x0 + r3) >> 17);
    out[i + 7] = clamp_u8((x0 - r3) >> 17);
    out[i + 1] = clamp_u8((x1 + r2) >> 17);
    out[i + 6] = clamp_u8((x1 - r2) >> 17);
    out[i + 2] = clamp_u8((x2 + r1) >> 17);
    out[i + 5] = clamp_u8((x2 - r1) >> 17);
    out[i + 3] = clamp_u8((x3 + r0) >> 17);
    out[i + 4] = clamp_u8((x3 - r0) >> 17);
  }
}

/* ================= JPEG Frame & Scan State ================= */

typedef struct {
  uint8_t id;
  uint8_t h_samp;
  uint8_t v_samp;
  uint8_t q_id;
  uint8_t dc_id;
  uint8_t ac_id;
  int     dc_pred;
  int     bx; /* width in 8x8 blocks */
  int     by; /* height in 8x8 blocks */
} JpegComp;

typedef struct {
  uint32_t width;
  uint32_t height;
  int      num_comps;
  int      is_progressive;
  int      max_h;
  int      max_v;
  int      mcu_w;
  int      mcu_h;
  int      restart_interval;
  int      adobe_transform; /* -1 unknown, 0 RGB/CMYK, 1 YCbCr, 2 YCCK */

  JpegComp comps[4];
  uint16_t qtables[4][64];
  uint8_t  qvalid[4];
  JpegHuff dc_huff[4];
  JpegHuff ac_huff[4];
} JpegDec;

static inline void emit_pixel_color_sink(
    FpHist* hist,
    FpL1Hist* l1,
    int num_comps,
    int adobe_transform,
    int is_rgb_ids,
    int c0, int c1, int c2, int c3,
    uint32_t weight) {
  uint8_t r, g, b;
  if (num_comps == 1) {
    r = g = b = clamp_u8(c0);
  } else if (num_comps == 3) {
    if (adobe_transform == 0 || is_rgb_ids) {
      r = clamp_u8(c0);
      g = clamp_u8(c1);
      b = clamp_u8(c2);
    } else {
      /* Standard ITU-R BT.601 JFIF YCbCr -> RGB */
      int y = c0;
      int cb = c1 - 128;
      int cr = c2 - 128;
      r = clamp_u8(y + ((91881 * cr + 32768) >> 16));
      g = clamp_u8(y - ((22554 * cb + 46802 * cr + 32768) >> 16));
      b = clamp_u8(y + ((116130 * cb + 32768) >> 16));
    }
  } else {
    /* 4-component CMYK / YCCK */
    int c = c0, m = c1, ye = c2, k = c3;
    if (adobe_transform == 2) {
      int y = c0, cb = c1 - 128, cr = c2 - 128;
      c = 255 - clamp_u8(y + ((91881 * cr + 32768) >> 16));
      m = 255 - clamp_u8(y - ((22554 * cb + 46802 * cr + 32768) >> 16));
      ye = 255 - clamp_u8(y + ((116130 * cb + 32768) >> 16));
      c = 255 - c;
      m = 255 - m;
      ye = 255 - ye;
    }
    r = clamp_u8((c * k + 127) / 255);
    g = clamp_u8((m * k + 127) / 255);
    b = clamp_u8((ye * k + 127) / 255);
  }

  if (l1) {
    if (weight == 1u) fp_l1_add_rgb(l1, r, g, b);
    else fp_l1_add_rgb_w(l1, r, g, b, weight);
  } else {
    if (weight == 1u) fp_hist_add_rgb(hist, r, g, b);
    else fp_hist_add_rgb_w(hist, r, g, b, weight);
  }
}

static inline void emit_pixel_color(
    FpHist* hist,
    int num_comps,
    int adobe_transform,
    int is_rgb_ids,
    int c0, int c1, int c2, int c3,
    uint32_t weight) {
  emit_pixel_color_sink(hist, NULL, num_comps, adobe_transform, is_rgb_ids, c0, c1, c2, c3, weight);
}

static inline int handle_restart(JpegDec* d, JpegBits* b, int* mcu_todo) {
  if (d->restart_interval <= 0) return 1;
  if (--(*mcu_todo) > 0) return 1;

  *mcu_todo = d->restart_interval;
  for (int c = 0; c < d->num_comps; ++c) d->comps[c].dc_pred = 0;

  /* Discard buffered bits and locate RSTm marker */
  if (b->hit_marker) {
    if (b->marker >= 0xD0u && b->marker <= 0xD7u) {
      b->hit_marker = 0;
      b->marker = 0;
      b->buf = 0;
      b->nbits = 0;
      return 1;
    }
    return 0; /* Hit EOI or another marker */
  }
  /* Scan forward to 0xFF 0xD0..0xD7 */
  if (b->ptr < b->end) {
    int unconsumed_bytes = b->nbits >> 3;
    if (unconsumed_bytes > 0 && unconsumed_bytes <= 8) {
      b->ptr -= unconsumed_bytes;
    }
  }
  b->buf = 0;
  b->nbits = 0;
  while (b->ptr + 1 < b->end) {
    if (b->ptr[0] == 0xFFu) {
      uint8_t m = b->ptr[1];
      if (m == 0xFFu) { b->ptr++; continue; }
      if (m == 0x00u) { b->ptr += 2; continue; }
      if (m >= 0xD0u && m <= 0xD7u) {
        b->ptr += 2;
        return 1;
      }
      b->hit_marker = 1;
      b->marker = m;
      b->ptr += 2;
      return 0;
    }
    b->ptr++;
  }
  return 0;
}

static inline int skip_ac_coeffs(JpegBits* b, const JpegHuff* ac_huff) {
  const uint16_t* skip2 = ac_huff->skip2;
  const uint16_t* skip1 = ac_huff->skip_fast;
  uint64_t buf = b->buf;
  int nbits = b->nbits;
  int k = 1;

  /* Fast double-symbol loop: guaranteed safe for k <= 47 since max single-symbol advance is 16 */
  while (k <= 47) {
    if (nbits < 16) {
      b->buf = buf;
      b->nbits = nbits;
      jbits_refill(b);
      buf = b->buf;
      nbits = b->nbits;
    }
    uint16_t e = skip2[(uint32_t)(buf >> (64 - JHUFF_SKIP2_BITS))];
    if (e != 0u) {
      int drop = e >> 7;
      k += (int)(e & 0x7Fu);
      buf <<= drop;
      nbits -= drop;
      continue;
    }
    b->buf = buf;
    b->nbits = nbits;
    int rs = jhuff_decode(b, ac_huff);
    if (rs < 0) return 0;
    if (rs == 0x00) return 1;
    int run = rs >> 4;
    int size = rs & 0x0F;
    k += run + 1;
    if (size > 0) jbits_skip(b, size);
    buf = b->buf;
    nbits = b->nbits;
  }

  /* Tail single-symbol loop for k in [48..63] */
  while (k < 64) {
    if (nbits < 16) {
      b->buf = buf;
      b->nbits = nbits;
      jbits_refill(b);
      buf = b->buf;
      nbits = b->nbits;
    }
    uint16_t e = skip1[(uint32_t)(buf >> (64 - JHUFF_FAST_BITS))];
    if (e != 0u) {
      int drop = e >> 7;
      k += (int)(e & 0x7Fu);
      buf <<= drop;
      nbits -= drop;
      continue;
    }
    b->buf = buf;
    b->nbits = nbits;
    int rs = jhuff_decode(b, ac_huff);
    if (rs < 0) return 0;
    if (rs == 0x00) return 1;
    int run = rs >> 4;
    int size = rs & 0x0F;
    k += run + 1;
    if (size > 0) jbits_skip(b, size);
    buf = b->buf;
    nbits = b->nbits;
  }

  b->buf = buf;
  b->nbits = nbits;
  return 1;
}

static const uint8_t* fast_skip_scan_to_marker(const uint8_t* p, const uint8_t* end) {
  while (p < end) {
    const uint8_t* ff = (const uint8_t*)memchr(p, 0xFF, (size_t)(end - p));
    if (!ff || ff + 1 >= end) return end;
    uint8_t next = ff[1];
    if (next == 0x00u || (next >= 0xD0u && next <= 0xD7u)) {
      p = ff + 2;
      continue;
    }
    if (next == 0xFFu) {
      p = ff + 1;
      continue;
    }
    return ff;
  }
  return end;
}

static int32_t decode_baseline_dc_interleaved(
    JpegDec* d,
    JpegBits* b,
    FpHist* hist,
    FpL1Hist* l1,
    int is_rgb_ids) {
  int mcu_todo = d->restart_interval;
  int max_h = d->max_h;
  int max_v = d->max_v;
  int q0[4];
  for (int c = 0; c < d->num_comps; ++c) {
    if (!d->qvalid[d->comps[c].q_id]) return FP_ERR_CORRUPT_DATA;
    if (!d->dc_huff[d->comps[c].dc_id].valid || !d->ac_huff[d->comps[c].ac_id].valid) {
      return FP_ERR_CORRUPT_DATA;
    }
    q0[c] = (int)d->qtables[d->comps[c].q_id][0];
    d->comps[c].dc_pred = 0;
  }

  /* Specialized ultra-fast 4:2:0 YCbCr direct-L1 loop (zero inner division, chroma once/MCU) */
  if (l1 && d->num_comps == 3 && !is_rgb_ids && d->adobe_transform != 0 &&
      max_h == 2 && max_v == 2 &&
      d->comps[0].h_samp == 2 && d->comps[0].v_samp == 2 &&
      d->comps[1].h_samp == 1 && d->comps[1].v_samp == 1 &&
      d->comps[2].h_samp == 1 && d->comps[2].v_samp == 1) {
    const JpegHuff* dh0 = &d->dc_huff[d->comps[0].dc_id];
    const JpegHuff* ah0 = &d->ac_huff[d->comps[0].ac_id];
    const JpegHuff* dh1 = &d->dc_huff[d->comps[1].dc_id];
    const JpegHuff* ah1 = &d->ac_huff[d->comps[1].ac_id];
    const JpegHuff* dh2 = &d->dc_huff[d->comps[2].dc_id];
    const JpegHuff* ah2 = &d->ac_huff[d->comps[2].ac_id];
    int qy = q0[0], qu = q0[1], qv = q0[2];
    int p0 = 0, p1 = 0, p2 = 0;
    for (int my = 0; my < d->mcu_h; ++my) {
      int base_py = my * 16;
      int row1_ok = ((uint32_t)(base_py + 8) < d->height);
      for (int mx = 0; mx < d->mcu_w; ++mx) {
        int base_px = mx * 16;
        uint8_t yv[4];
        for (int bi = 0; bi < 4; ++bi) {
          int s = jhuff_decode(b, dh0);
          if (s < 0 || s > 15) return FP_ERR_CORRUPT_DATA;
          p0 += jbits_receive_extend(b, s);
          yv[bi] = clamp_u8(((p0 * qy + 4) >> 3) + 128);
          if (!skip_ac_coeffs(b, ah0)) return FP_ERR_CORRUPT_DATA;
        }
        int s1 = jhuff_decode(b, dh1);
        if (s1 < 0 || s1 > 15) return FP_ERR_CORRUPT_DATA;
        p1 += jbits_receive_extend(b, s1);
        int cb = clamp_u8(((p1 * qu + 4) >> 3) + 128) - 128;
        if (!skip_ac_coeffs(b, ah1)) return FP_ERR_CORRUPT_DATA;

        int s2 = jhuff_decode(b, dh2);
        if (s2 < 0 || s2 > 15) return FP_ERR_CORRUPT_DATA;
        p2 += jbits_receive_extend(b, s2);
        int cr = clamp_u8(((p2 * qv + 4) >> 3) + 128) - 128;
        if (!skip_ac_coeffs(b, ah2)) return FP_ERR_CORRUPT_DATA;

        int dr = (91881 * cr + 32768) >> 16;
        int dg = (22554 * cb + 46802 * cr + 32768) >> 16;
        int db = (116130 * cb + 32768) >> 16;
        int col1_ok = ((uint32_t)(base_px + 8) < d->width);

        fp_l1_add_rgb(l1, clamp_u8(yv[0] + dr), clamp_u8(yv[0] - dg), clamp_u8(yv[0] + db));
        if (col1_ok) {
          fp_l1_add_rgb(l1, clamp_u8(yv[1] + dr), clamp_u8(yv[1] - dg), clamp_u8(yv[1] + db));
        }
        if (row1_ok) {
          fp_l1_add_rgb(l1, clamp_u8(yv[2] + dr), clamp_u8(yv[2] - dg), clamp_u8(yv[2] + db));
          if (col1_ok) {
            fp_l1_add_rgb(l1, clamp_u8(yv[3] + dr), clamp_u8(yv[3] - dg), clamp_u8(yv[3] + db));
          }
        }

        if (d->restart_interval > 0 && (mx + 1 < d->mcu_w || my + 1 < d->mcu_h)) {
          if (!handle_restart(d, b, &mcu_todo)) {
            d->comps[0].dc_pred = 0; d->comps[1].dc_pred = 0; d->comps[2].dc_pred = 0;
            return FP_OK;
          }
          if (mcu_todo == d->restart_interval) { p0 = 0; p1 = 0; p2 = 0; }
        }
      }
    }
    return FP_OK;
  }

  /* Maximum blocks per component in one MCU is max_h * max_v <= 16 */
  uint8_t dc_vals[4][16];

  for (int my = 0; my < d->mcu_h; ++my) {
    int base_py = my * max_v * 8;
    for (int mx = 0; mx < d->mcu_w; ++mx) {
      int base_px = mx * max_h * 8;

      for (int c = 0; c < d->num_comps; ++c) {
        JpegComp* comp = &d->comps[c];
        const JpegHuff* dh = &d->dc_huff[comp->dc_id];
        const JpegHuff* ah = &d->ac_huff[comp->ac_id];
        int nb = comp->h_samp * comp->v_samp;
        for (int bi = 0; bi < nb; ++bi) {
          int s = jhuff_decode(b, dh);
          if (s < 0 || s > 15) return FP_ERR_CORRUPT_DATA;
          int diff = jbits_receive_extend(b, s);
          comp->dc_pred += diff;
          int dc = ((comp->dc_pred * q0[c] + 4) >> 3) + 128;
          dc_vals[c][bi] = clamp_u8(dc);
          if (!skip_ac_coeffs(b, ah)) return FP_ERR_CORRUPT_DATA;
        }
      }

      /* Emit one exact 8x8 block-averaged pixel per finest block inside image bounds */
      for (int vy = 0; vy < max_v; ++vy) {
        int py = base_py + vy * 8;
        if ((uint32_t)py >= d->height) continue;
        for (int hx = 0; hx < max_h; ++hx) {
          int px = base_px + hx * 8;
          if ((uint32_t)px >= d->width) continue;

          int cval[4] = {0, 128, 128, 255};
          for (int c = 0; c < d->num_comps; ++c) {
            int cx = (hx * d->comps[c].h_samp) / max_h;
            int cy = (vy * d->comps[c].v_samp) / max_v;
            cval[c] = dc_vals[c][cy * d->comps[c].h_samp + cx];
          }
          emit_pixel_color_sink(hist, l1, d->num_comps, d->adobe_transform, is_rgb_ids,
                                cval[0], cval[1], cval[2], cval[3], 1u);
        }
      }

      if (d->restart_interval > 0 && (mx + 1 < d->mcu_w || my + 1 < d->mcu_h)) {
        if (!handle_restart(d, b, &mcu_todo)) break;
      }
    }
  }
  return FP_OK;
}

/* Single-pass zero-dc_grid progressive DC fast path (Ss=0, Se=0, Ah=0, Al<=1, ns=num_comps).
 * For standard progressive scripts (e.g., libjpeg/mozjpeg/Pillow), Scan 0 carries all
 * components' DC at Al=0 or Al=1 (<= 0.5/255 bias after /8 DCT scaling, zero-mean in L1 bins)
 * in the first ~10-15% of the file, avoiding dc_grid allocation and skipping 85%+ of the file! */
static int32_t decode_progressive_dc_direct(
    JpegDec* d,
    JpegBits* b,
    const int scan_comp_idx[4],
    int al,
    FpHist* hist,
    FpL1Hist* l1,
    int is_rgb_ids) {
  int mcu_todo = d->restart_interval;
  int max_h = d->max_h;
  int max_v = d->max_v;
  int q0[4];
  for (int c = 0; c < d->num_comps; ++c) {
    if (!d->qvalid[d->comps[c].q_id] || !d->dc_huff[d->comps[c].dc_id].valid) {
      return FP_ERR_CORRUPT_DATA;
    }
    q0[c] = (int)d->qtables[d->comps[c].q_id][0];
    d->comps[c].dc_pred = 0;
  }
  int al_bias = 0; /* Preserve exact zero-chroma neutrality (Cb=Cr=0 stays 0) matching libjpeg Scan 0 */

  /* Ultra-fast 4:2:0 YCbCr direct-L1 single pass (zero dc_grid, zero AC scan bytes read!) */
  if (l1 && d->num_comps == 3 && !is_rgb_ids && d->adobe_transform != 0 &&
      scan_comp_idx[0] == 0 && scan_comp_idx[1] == 1 && scan_comp_idx[2] == 2 &&
      max_h == 2 && max_v == 2 &&
      d->comps[0].h_samp == 2 && d->comps[0].v_samp == 2 &&
      d->comps[1].h_samp == 1 && d->comps[1].v_samp == 1 &&
      d->comps[2].h_samp == 1 && d->comps[2].v_samp == 1) {
    const JpegHuff* dh0 = &d->dc_huff[d->comps[0].dc_id];
    const JpegHuff* dh1 = &d->dc_huff[d->comps[1].dc_id];
    const JpegHuff* dh2 = &d->dc_huff[d->comps[2].dc_id];
    int qy = q0[0], qu = q0[1], qv = q0[2];
    int p0 = 0, p1 = 0, p2 = 0;
    for (int my = 0; my < d->mcu_h; ++my) {
      int base_py = my * 16;
      int row1_ok = ((uint32_t)(base_py + 8) < d->height);
      for (int mx = 0; mx < d->mcu_w; ++mx) {
        int base_px = mx * 16;
        uint8_t yv[4];
        for (int bi = 0; bi < 4; ++bi) {
          int s = jhuff_decode(b, dh0);
          if (s < 0 || s > 15) return FP_ERR_CORRUPT_DATA;
          p0 += jbits_receive_extend(b, s);
          int dc = ((int)((uint32_t)p0 << al)) + al_bias;
          yv[bi] = clamp_u8(((dc * qy + 4) >> 3) + 128);
        }
        int s1 = jhuff_decode(b, dh1);
        if (s1 < 0 || s1 > 15) return FP_ERR_CORRUPT_DATA;
        p1 += jbits_receive_extend(b, s1);
        int cb = clamp_u8(((((int)((uint32_t)p1 << al) + al_bias) * qu + 4) >> 3) + 128) - 128;

        int s2 = jhuff_decode(b, dh2);
        if (s2 < 0 || s2 > 15) return FP_ERR_CORRUPT_DATA;
        p2 += jbits_receive_extend(b, s2);
        int cr = clamp_u8(((((int)((uint32_t)p2 << al) + al_bias) * qv + 4) >> 3) + 128) - 128;

        int dr = (91881 * cr + 32768) >> 16;
        int dg = (22554 * cb + 46802 * cr + 32768) >> 16;
        int db = (116130 * cb + 32768) >> 16;
        int col1_ok = ((uint32_t)(base_px + 8) < d->width);

        fp_l1_add_rgb(l1, clamp_u8(yv[0] + dr), clamp_u8(yv[0] - dg), clamp_u8(yv[0] + db));
        if (col1_ok) {
          fp_l1_add_rgb(l1, clamp_u8(yv[1] + dr), clamp_u8(yv[1] - dg), clamp_u8(yv[1] + db));
        }
        if (row1_ok) {
          fp_l1_add_rgb(l1, clamp_u8(yv[2] + dr), clamp_u8(yv[2] - dg), clamp_u8(yv[2] + db));
          if (col1_ok) {
            fp_l1_add_rgb(l1, clamp_u8(yv[3] + dr), clamp_u8(yv[3] - dg), clamp_u8(yv[3] + db));
          }
        }

        if (d->restart_interval > 0 && (mx + 1 < d->mcu_w || my + 1 < d->mcu_h)) {
          if (!handle_restart(d, b, &mcu_todo)) return FP_OK;
          if (mcu_todo == d->restart_interval) { p0 = 0; p1 = 0; p2 = 0; }
        }
      }
    }
    return FP_OK;
  }

  uint8_t dc_vals[4][16];
  for (int my = 0; my < d->mcu_h; ++my) {
    int base_py = my * max_v * 8;
    for (int mx = 0; mx < d->mcu_w; ++mx) {
      int base_px = mx * max_h * 8;
      for (int i = 0; i < d->num_comps; ++i) {
        int c = scan_comp_idx[i];
        JpegComp* comp = &d->comps[c];
        const JpegHuff* dh = &d->dc_huff[comp->dc_id];
        int nb = comp->h_samp * comp->v_samp;
        for (int bi = 0; bi < nb; ++bi) {
          int s = jhuff_decode(b, dh);
          if (s < 0 || s > 15) return FP_ERR_CORRUPT_DATA;
          comp->dc_pred += jbits_receive_extend(b, s);
          int dc = ((int)((uint32_t)comp->dc_pred << al)) + al_bias;
          dc_vals[c][bi] = clamp_u8(((dc * q0[c] + 4) >> 3) + 128);
        }
      }
      for (int vy = 0; vy < max_v; ++vy) {
        int py = base_py + vy * 8;
        if ((uint32_t)py >= d->height) continue;
        for (int hx = 0; hx < max_h; ++hx) {
          int px = base_px + hx * 8;
          if ((uint32_t)px >= d->width) continue;
          int cval[4] = {0, 128, 128, 255};
          for (int c = 0; c < d->num_comps; ++c) {
            int cx = (hx * d->comps[c].h_samp) / max_h;
            int cy = (vy * d->comps[c].v_samp) / max_v;
            cval[c] = dc_vals[c][cy * d->comps[c].h_samp + cx];
          }
          emit_pixel_color_sink(hist, l1, d->num_comps, d->adobe_transform, is_rgb_ids,
                                cval[0], cval[1], cval[2], cval[3], 1u);
        }
      }
      if (d->restart_interval > 0 && (mx + 1 < d->mcu_w || my + 1 < d->mcu_h)) {
        if (!handle_restart(d, b, &mcu_todo)) break;
      }
    }
  }
  return FP_OK;
}

typedef struct {
  JpegBits b;
  int      dc_pred[4];
  int      ac_chroma;
  int      mx;
  int      my;
  uint8_t  dc_y[16];
  uint8_t  dc_u[16];
  uint8_t  dc_v[16];
  uint8_t  n_dc;
} SparseAcSnap;

#define FP_SPARSE_AC_CAP 32

static inline void sparse_heap_sift_down(SparseAcSnap* h, int n, int i) {
  for (;;) {
    int l = 2 * i + 1, r = l + 1, sm = i;
    if (l < n && h[l].ac_chroma < h[sm].ac_chroma) sm = l;
    if (r < n && h[r].ac_chroma < h[sm].ac_chroma) sm = r;
    if (sm == i) break;
    SparseAcSnap t = h[i];
    h[i] = h[sm];
    h[sm] = t;
    i = sm;
  }
}

static inline void sparse_heap_push(SparseAcSnap* h, int* n, int cap, const SparseAcSnap* s) {
  if (*n < cap) {
    int i = (*n)++;
    h[i] = *s;
    while (i > 0) {
      int p = (i - 1) >> 1;
      if (h[p].ac_chroma <= h[i].ac_chroma) break;
      SparseAcSnap t = h[p];
      h[p] = h[i];
      h[i] = t;
      i = p;
    }
  } else if (s->ac_chroma > h[0].ac_chroma) {
    h[0] = *s;
    sparse_heap_sift_down(h, cap, 0);
  }
}

static inline int skip_ac_bits_approx(JpegBits* b, const JpegHuff* ah, int* out_bits) {
  int k = 1, bits = 0;
  while (k < 64) {
    if (b->nbits < 16) jbits_refill(b);
    if (k <= 47) {
      uint16_t e = ah->skip2[(uint32_t)(b->buf >> (64 - JHUFF_SKIP2_BITS))];
      if (e != 0u) {
        int c = e >> 7, ka = e & 127;
        b->buf <<= c;
        b->nbits -= c;
        bits += c;
        if (ka >= 64) { *out_bits = bits; return 1; }
        k += ka;
        continue;
      }
    }
    int pre_nbits = b->nbits;
    const uint8_t* pre_ptr = b->ptr;
    int rs = jhuff_decode(b, ah);
    if (rs < 0) return 0;
    int refilled_bits = (int)((b->ptr - pre_ptr) << 3);
    int code_bits = pre_nbits + refilled_bits - b->nbits;
    if (code_bits > 0 && code_bits <= 32) bits += code_bits;
    if (rs == 0x00) { *out_bits = bits; return 1; }
    k += (rs >> 4);
    if (k >= 64) return 0;
    int sz = rs & 0x0F;
    if (sz > 0) { jbits_skip(b, sz); bits += sz; }
    k++;
  }
  *out_bits = bits;
  return 1;
}

static void sparse_idct_replace(
    const JpegDec* d,
    const SparseAcSnap* sn,
    FpHist* hist,
    int is_rgb_ids) {
  int max_h = d->max_h, max_v = d->max_v, mw = max_h * 8, mh = max_v * 8;
  int bpx = sn->mx * mw, bpy = sn->my * mh;
  int use_rgb = (is_rgb_ids || d->adobe_transform == 0);

  int bi_idx = 0;
  for (int vy = 0; vy < max_v; ++vy) {
    int by0 = bpy + vy * 8;
    int bh = (by0 + 8 <= (int)d->height) ? 8 : ((int)d->height > by0 ? (int)d->height - by0 : 0);
    for (int hx = 0; hx < max_h; ++hx) {
      int bx0 = bpx + hx * 8;
      int bw = (bx0 + 8 <= (int)d->width) ? 8 : ((int)d->width > bx0 ? (int)d->width - bx0 : 0);
      uint32_t exact_w = (uint32_t)(bw * bh);
      if (exact_w > 0u && bi_idx < sn->n_dc) {
        int yv = sn->dc_y[bi_idx], u = sn->dc_u[bi_idx], v = sn->dc_v[bi_idx];
        uint8_t r8, g8, b8;
        if (use_rgb) {
          r8 = (uint8_t)yv; g8 = (uint8_t)u; b8 = (uint8_t)v;
        } else {
          int cb = u - 128, cr = v - 128;
          r8 = clamp_u8(yv + ((91881 * cr + 32768) >> 16));
          g8 = clamp_u8(yv - ((22554 * cb + 46802 * cr + 32768) >> 16));
          b8 = clamp_u8(yv + ((116130 * cb + 32768) >> 16));
        }
        fp_hist_sub_rgb_w(hist, r8, g8, b8, exact_w);
      }
      bi_idx++;
    }
  }

  JpegBits b = sn->b;
  int pred[4] = { sn->dc_pred[0], sn->dc_pred[1], sn->dc_pred[2], sn->dc_pred[3] };
  uint8_t blocks[4][16][64];
  int16_t coef[64];
  for (int c = 0; c < d->num_comps; ++c) {
    const JpegComp* comp = &d->comps[c];
    int nb = comp->h_samp * comp->v_samp;
    for (int bi = 0; bi < nb; ++bi) {
      memset(coef, 0, sizeof(coef));
      int s = jhuff_decode(&b, &d->dc_huff[comp->dc_id]);
      if (s < 0 || s > 15) return;
      pred[c] += jbits_receive_extend(&b, s);
      coef[0] = (int16_t)(pred[c] * (int)d->qtables[comp->q_id][0]);
      int k = 1;
      while (k < 64) {
        int rs = jhuff_decode(&b, &d->ac_huff[comp->ac_id]);
        if (rs < 0) return;
        if (rs == 0x00) break;
        k += (rs >> 4);
        if (k >= 64) break;
        int sz = rs & 0x0F;
        if (sz > 0) {
          coef[kZigZag[k]] = (int16_t)(jbits_receive_extend(&b, sz) * (int)d->qtables[comp->q_id][k]);
        }
        k++;
      }
      fp_idct_8x8(coef, blocks[c][bi]);
    }
  }
  for (int y = 0; y < mh; ++y) {
    if ((uint32_t)(bpy + y) >= d->height) break;
    for (int x = 0; x < mw; ++x) {
      if ((uint32_t)(bpx + x) >= d->width) break;
      int cv[4] = {0, 128, 128, 255};
      for (int c = 0; c < d->num_comps; ++c) {
        int hs = d->comps[c].h_samp, vs = d->comps[c].v_samp;
        int sx = (x * hs) / max_h, sy = (y * vs) / max_v;
        cv[c] = blocks[c][(sy >> 3) * hs + (sx >> 3)][(sy & 7) * 8 + (sx & 7)];
      }
      emit_pixel_color(hist, d->num_comps, d->adobe_transform, is_rgb_ids,
                       cv[0], cv[1], cv[2], cv[3], 1u);
    }
  }
}

static int32_t decode_baseline_sparse_ac_interleaved(
    JpegDec* d,
    JpegBits* b,
    FpHist* hist,
    int is_rgb_ids) {
  if (d->num_comps != 3 || d->restart_interval != 0) {
    return decode_baseline_dc_interleaved(d, b, hist, NULL, is_rgb_ids);
  }
  int q0[3];
  for (int c = 0; c < 3; ++c) {
    if (!d->qvalid[d->comps[c].q_id]) return FP_ERR_CORRUPT_DATA;
    if (!d->dc_huff[d->comps[c].dc_id].valid || !d->ac_huff[d->comps[c].ac_id].valid) {
      return FP_ERR_CORRUPT_DATA;
    }
    q0[c] = (int)d->qtables[d->comps[c].q_id][0];
    d->comps[c].dc_pred = 0;
  }

  SparseAcSnap heap[FP_SPARSE_AC_CAP];
  int nh = 0;
  int max_h = d->max_h, max_v = d->max_v;
  uint8_t dcv[3][16];

  for (int my = 0; my < d->mcu_h; ++my) {
    int bpy = my * max_v * 8;
    for (int mx = 0; mx < d->mcu_w; ++mx) {
      int bpx = mx * max_h * 8;
      JpegBits sb = *b;
      int sp0 = d->comps[0].dc_pred, sp1 = d->comps[1].dc_pred, sp2 = d->comps[2].dc_pred;
      int ac_ch = 0;

      for (int c = 0; c < 3; ++c) {
        JpegComp* comp = &d->comps[c];
        const JpegHuff* dh = &d->dc_huff[comp->dc_id];
        const JpegHuff* ah = &d->ac_huff[comp->ac_id];
        int nb = comp->h_samp * comp->v_samp;
        for (int bi = 0; bi < nb; ++bi) {
          int s = jhuff_decode(b, dh);
          if (s < 0 || s > 15) return FP_ERR_CORRUPT_DATA;
          comp->dc_pred += jbits_receive_extend(b, s);
          dcv[c][bi] = clamp_u8(((comp->dc_pred * q0[c] + 4) >> 3) + 128);
          if (c > 0) {
            int ab = 0;
            if (!skip_ac_bits_approx(b, ah, &ab)) return FP_ERR_CORRUPT_DATA;
            ac_ch += ab;
          } else {
            if (!skip_ac_coeffs(b, ah)) return FP_ERR_CORRUPT_DATA;
          }
        }
      }

      SparseAcSnap sn;
      sn.b = sb;
      sn.dc_pred[0] = sp0; sn.dc_pred[1] = sp1; sn.dc_pred[2] = sp2; sn.dc_pred[3] = 0;
      sn.ac_chroma = ac_ch;
      sn.mx = mx;
      sn.my = my;
      sn.n_dc = 0;

      for (int vy = 0; vy < max_v; ++vy) {
        int by0 = bpy + vy * 8;
        int bh = (by0 + 8 <= (int)d->height) ? 8 : ((int)d->height > by0 ? (int)d->height - by0 : 0);
        for (int hx = 0; hx < max_h; ++hx) {
          int bx0 = bpx + hx * 8;
          int bw = (bx0 + 8 <= (int)d->width) ? 8 : ((int)d->width > bx0 ? (int)d->width - bx0 : 0);
          int yv = dcv[0][vy * max_h + hx];
          int u  = dcv[1][(vy * d->comps[1].v_samp / max_v) * d->comps[1].h_samp +
                          (hx * d->comps[1].h_samp / max_h)];
          int v  = dcv[2][(vy * d->comps[2].v_samp / max_v) * d->comps[2].h_samp +
                          (hx * d->comps[2].h_samp / max_h)];
          uint32_t ew = (uint32_t)(bw * bh);
          if (ew > 0u) {
            emit_pixel_color(hist, 3, d->adobe_transform, is_rgb_ids, yv, u, v, 255, ew);
          }
          if (sn.n_dc < 16) {
            sn.dc_y[sn.n_dc] = (uint8_t)yv;
            sn.dc_u[sn.n_dc] = (uint8_t)u;
            sn.dc_v[sn.n_dc] = (uint8_t)v;
            sn.n_dc++;
          }
        }
      }

      if (ac_ch >= 24 && (nh < FP_SPARSE_AC_CAP || ac_ch > heap[0].ac_chroma)) {
        sparse_heap_push(heap, &nh, FP_SPARSE_AC_CAP, &sn);
      }
    }
  }

  for (int i = 0; i < nh; ++i) {
    sparse_idct_replace(d, &heap[i], hist, is_rgb_ids);
  }
  return FP_OK;
}

static int32_t decode_baseline_full_interleaved(
    JpegDec* d,
    JpegBits* b,
    FpHist* hist,
    FpL1Hist* l1,
    int is_rgb_ids) {
  int mcu_todo = d->restart_interval;
  int max_h = d->max_h;
  int max_v = d->max_v;
  int mcu_px_w = max_h * 8;
  int mcu_px_h = max_v * 8;

  for (int c = 0; c < d->num_comps; ++c) {
    if (!d->qvalid[d->comps[c].q_id]) return FP_ERR_CORRUPT_DATA;
    if (!d->dc_huff[d->comps[c].dc_id].valid || !d->ac_huff[d->comps[c].ac_id].valid) {
      return FP_ERR_CORRUPT_DATA;
    }
    d->comps[c].dc_pred = 0;
  }

  /* Stride if huge image (> 16M pixels) to guarantee uint32 histogram safety */
  uint64_t total_px = (uint64_t)d->width * (uint64_t)d->height;
  int step = (total_px > 16000000ULL) ? 2 : 1;

  uint8_t blocks[4][16][64];
  int16_t coef[64];

  for (int my = 0; my < d->mcu_h; ++my) {
    int base_py = my * mcu_px_h;
    for (int mx = 0; mx < d->mcu_w; ++mx) {
      int base_px = mx * mcu_px_w;

      for (int c = 0; c < d->num_comps; ++c) {
        JpegComp* comp = &d->comps[c];
        const JpegHuff* dh = &d->dc_huff[comp->dc_id];
        const JpegHuff* ah = &d->ac_huff[comp->ac_id];
        const uint16_t* qt = d->qtables[comp->q_id];
        int nb = comp->h_samp * comp->v_samp;

        for (int bi = 0; bi < nb; ++bi) {
          memset(coef, 0, sizeof(coef));
          int s = jhuff_decode(b, dh);
          if (s < 0 || s > 15) return FP_ERR_CORRUPT_DATA;
          comp->dc_pred += jbits_receive_extend(b, s);
          coef[0] = (int16_t)(comp->dc_pred * (int)qt[0]);

          int k = 1;
          while (k < 64) {
            int rs = jhuff_decode(b, ah);
            if (rs < 0) return FP_ERR_CORRUPT_DATA;
            if (rs == 0x00) break;
            int run = rs >> 4;
            int size = rs & 0x0F;
            k += run;
            if (k >= 64) break;
            if (size > 0) {
              int val = jbits_receive_extend(b, size);
              coef[kZigZag[k]] = (int16_t)(val * (int)qt[k]);
            }
            k++;
          }
          fp_idct_8x8(coef, blocks[c][bi]);
        }
      }

      for (int y = 0; y < mcu_px_h; y += step) {
        int py = base_py + y;
        if ((uint32_t)py >= d->height) break;
        for (int x = 0; x < mcu_px_w; x += step) {
          int px = base_px + x;
          if ((uint32_t)px >= d->width) break;

          int cval[4] = {0, 128, 128, 255};
          for (int c = 0; c < d->num_comps; ++c) {
            int hs = d->comps[c].h_samp;
            int vs = d->comps[c].v_samp;
            int sx = (x * hs) / max_h;
            int sy = (y * vs) / max_v;
            int bx = sx >> 3;
            int by = sy >> 3;
            cval[c] = blocks[c][by * hs + bx][(sy & 7) * 8 + (sx & 7)];
          }
          emit_pixel_color_sink(hist, l1, d->num_comps, d->adobe_transform, is_rgb_ids,
                                cval[0], cval[1], cval[2], cval[3], 1u);
        }
      }

      if (d->restart_interval > 0 && (mx + 1 < d->mcu_w || my + 1 < d->mcu_h)) {
        if (!handle_restart(d, b, &mcu_todo)) break;
      }
    }
  }
  return FP_OK;
}

static FP_THREAD_LOCAL FpProgDiag g_fp_last_prog_diag;

int fp_jpeg_last_prog_diag(FpProgDiag* out) {
  if (!out) return 0;
  *out = g_fp_last_prog_diag;
  return 1;
}

static int32_t fp_decode_jpeg_common(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpHist* hist,
    FpL1Hist* l1,
    FpImageInfo* info) {
  memset(&g_fp_last_prog_diag, 0, sizeof(g_fp_last_prog_diag));
  g_fp_last_prog_diag.bytes_total = len;
  if (!data || len < 4 || data[0] != 0xFFu || data[1] != 0xD8u) {
    return FP_ERR_UNSUPPORTED_FMT;
  }

  JpegDec* d = (JpegDec*)calloc(1, sizeof(JpegDec));
  if (!d) return FP_ERR_ALLOC;
  d->adobe_transform = -1;

  const uint8_t* p = data + 2;
  const uint8_t* end = data + len;

  int sof_seen = 0;
  int is_rgb_ids = 0;

  /* Optional DC grids for Progressive (SOF2) or multi-scan non-interleaved JPEGs */
  int16_t* dc_grid[4] = {NULL, NULL, NULL, NULL};
  int dc_has_first[4] = {0, 0, 0, 0};
  int dc_al[4] = {99, 99, 99, 99};
  int used_grid = 0;
  int used_full_idct = 0;
  int used_sparse_ac = 0;
  int32_t status = FP_OK;

  while (p < end) {
    /* Find next marker */
    if (*p != 0xFFu) {
      p++;
      continue;
    }
    while (p < end && *p == 0xFFu) p++;
    if (p >= end) break;
    uint8_t marker = *p++;

    if (marker == 0xD9u) break; /* EOI */
    if (marker == 0x00u || (marker >= 0xD0u && marker <= 0xD7u) || marker == 0x01u) continue;

    if (p + 2 > end) { status = FP_ERR_CORRUPT_DATA; break; }
    uint16_t seg_len = (uint16_t)((p[0] << 8) | p[1]);
    if (seg_len < 2 || p + seg_len > end) { status = FP_ERR_CORRUPT_DATA; break; }
    const uint8_t* seg = p + 2;
    const uint8_t* seg_end = p + seg_len;
    p = seg_end;

    if (marker == 0xDBu) {
      /* DQT */
      const uint8_t* q = seg;
      while (q < seg_end) {
        uint8_t pq_tq = *q++;
        int prec = pq_tq >> 4;
        int tq = pq_tq & 0x0F;
        if (tq > 3) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
        if (prec == 0) {
          if (q + 64 > seg_end) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
          for (int i = 0; i < 64; ++i) d->qtables[tq][i] = q[i];
          q += 64;
        } else if (prec == 1) {
          if (q + 128 > seg_end) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
          for (int i = 0; i < 64; ++i) {
            d->qtables[tq][i] = (uint16_t)((q[2 * i] << 8) | q[2 * i + 1]);
          }
          q += 128;
        } else {
          status = FP_ERR_UNSUPPORTED_FMT;
          goto cleanup;
        }
        d->qvalid[tq] = 1;
      }
    } else if (marker == 0xC4u) {
      /* DHT */
      const uint8_t* h = seg;
      while (h < seg_end) {
        if (h + 17 > seg_end) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
        uint8_t tc_th = *h++;
        int tc = tc_th >> 4;
        int th = tc_th & 0x0F;
        if (tc > 1 || th > 3) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
        uint8_t bits[17];
        bits[0] = 0;
        int total = 0;
        for (int i = 1; i <= 16; ++i) {
          bits[i] = *h++;
          total += bits[i];
        }
        if (h + total > seg_end) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
        JpegHuff* tbl = (tc == 0) ? &d->dc_huff[th] : &d->ac_huff[th];
        if (!jhuff_build(tbl, bits, h, total)) {
          status = FP_ERR_CORRUPT_DATA;
          goto cleanup;
        }
        h += total;
      }
    } else if (marker == 0xDDu) {
      /* DRI */
      if (seg + 2 <= seg_end) {
        d->restart_interval = (seg[0] << 8) | seg[1];
      }
    } else if (marker == 0xEEu) {
      /* Adobe APP14 */
      if (seg + 12 <= seg_end && memcmp(seg, "Adobe", 5) == 0) {
        d->adobe_transform = seg[11];
      }
    } else if (marker == 0xC0u || marker == 0xC1u || marker == 0xC2u) {
      /* SOF0 (Baseline), SOF1 (Extended Sequential), SOF2 (Progressive) */
      if (seg + 6 > seg_end) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
      int precision = seg[0];
      if (precision != 8) { status = FP_ERR_UNSUPPORTED_FMT; goto cleanup; }
      d->height = (uint32_t)((seg[1] << 8) | seg[2]);
      d->width = (uint32_t)((seg[3] << 8) | seg[4]);
      d->num_comps = seg[5];
      d->is_progressive = (marker == 0xC2u) ? 1 : 0;

      if (d->width == 0 || d->height == 0 ||
          (d->num_comps != 1 && d->num_comps != 3 && d->num_comps != 4)) {
        status = FP_ERR_UNSUPPORTED_FMT;
        goto cleanup;
      }
      if (seg + 6 + d->num_comps * 3 > seg_end) {
        status = FP_ERR_CORRUPT_DATA;
        goto cleanup;
      }

      d->max_h = 1;
      d->max_v = 1;
      for (int c = 0; c < d->num_comps; ++c) {
        const uint8_t* cs = seg + 6 + c * 3;
        d->comps[c].id = cs[0];
        d->comps[c].h_samp = cs[1] >> 4;
        d->comps[c].v_samp = cs[1] & 0x0F;
        d->comps[c].q_id = cs[2];
        if (d->comps[c].h_samp == 0 || d->comps[c].h_samp > 4 ||
            d->comps[c].v_samp == 0 || d->comps[c].v_samp > 4 ||
            d->comps[c].q_id > 3) {
          status = FP_ERR_UNSUPPORTED_FMT;
          goto cleanup;
        }
        if (d->comps[c].h_samp > d->max_h) d->max_h = d->comps[c].h_samp;
        if (d->comps[c].v_samp > d->max_v) d->max_v = d->comps[c].v_samp;
      }

      if (d->num_comps == 3 &&
          d->comps[0].id == 'R' && d->comps[1].id == 'G' && d->comps[2].id == 'B') {
        is_rgb_ids = 1;
      }

      d->mcu_w = (int)((d->width + (uint32_t)(d->max_h * 8 - 1)) / (uint32_t)(d->max_h * 8));
      d->mcu_h = (int)((d->height + (uint32_t)(d->max_v * 8 - 1)) / (uint32_t)(d->max_v * 8));
      for (int c = 0; c < d->num_comps; ++c) {
        d->comps[c].bx = (int)((d->width * (uint32_t)d->comps[c].h_samp + (uint32_t)(d->max_h * 8 - 1)) /
                               (uint32_t)(d->max_h * 8));
        d->comps[c].by = (int)((d->height * (uint32_t)d->comps[c].v_samp + (uint32_t)(d->max_v * 8 - 1)) /
                               (uint32_t)(d->max_v * 8));
      }
      sof_seen = 1;
    } else if ((marker >= 0xC3u && marker <= 0xCFu) && marker != 0xC4u && marker != 0xC8u && marker != 0xCCu) {
      /* Lossless / Arithmetic / Differential SOF -> unsupported */
      status = FP_ERR_UNSUPPORTED_FMT;
      goto cleanup;
    } else if (marker == 0xDAu) {
      /* SOS: Start of Scan */
      if (!sof_seen || seg + 1 > seg_end) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
      int ns = seg[0];
      if (ns < 1 || ns > d->num_comps || seg + 1 + ns * 2 + 3 > seg_end) {
        status = FP_ERR_CORRUPT_DATA;
        goto cleanup;
      }
      int scan_comp_idx[4];
      for (int i = 0; i < ns; ++i) {
        uint8_t cid = seg[1 + i * 2];
        uint8_t td_ta = seg[2 + i * 2];
        int found = -1;
        for (int c = 0; c < d->num_comps; ++c) {
          if (d->comps[c].id == cid) { found = c; break; }
        }
        if (found < 0) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
        scan_comp_idx[i] = found;
        d->comps[found].dc_id = td_ta >> 4;
        d->comps[found].ac_id = td_ta & 0x0F;
        if (d->comps[found].dc_id > 3 || d->comps[found].ac_id > 3) {
          status = FP_ERR_CORRUPT_DATA;
          goto cleanup;
        }
      }
      int ss = seg[1 + ns * 2];
      int se = seg[2 + ns * 2];
      int ah = seg[3 + ns * 2] >> 4;
      int al = seg[3 + ns * 2] & 0x0F;

      if (d->is_progressive) {
        g_fp_last_prog_diag.is_progressive = 1;
        g_fp_last_prog_diag.num_comps = d->num_comps;
        if (g_fp_last_prog_diag.scans_visited == 0) {
          g_fp_last_prog_diag.scan0_ns = ns;
          g_fp_last_prog_diag.scan0_ss = ss;
          g_fp_last_prog_diag.scan0_se = se;
          g_fp_last_prog_diag.scan0_ah = ah;
          g_fp_last_prog_diag.scan0_al = al;
        }
        g_fp_last_prog_diag.scans_visited++;
      }

      /* Case 1: Single-scan interleaved Baseline/Sequential JPEG (99% of baseline JPEGs) */
      if (!d->is_progressive && ns == d->num_comps) {
        JpegBits bits;
        jbits_init(&bits, p, end);
        int do_full = (flags & FP_FLAG_FORCE_FULL_DECODE) ||
                      (d->width < 256u && d->height < 256u);
        if (do_full) {
          used_full_idct = 1;
          status = decode_baseline_full_interleaved(d, &bits, hist, l1, is_rgb_ids);
        } else if (!l1 && (flags & FP_FLAG_SPARSE_AC) && d->num_comps == 3 && d->restart_interval == 0) {
          used_sparse_ac = 1;
          status = decode_baseline_sparse_ac_interleaved(d, &bits, hist, is_rgb_ids);
        } else {
          status = decode_baseline_dc_interleaved(d, &bits, hist, l1, is_rgb_ids);
        }
        break;
      }

      /* Case 2: Progressive JPEG (SOF2) or Multi-scan non-interleaved Baseline JPEG */
      if (d->is_progressive && ((flags & FP_FLAG_FORCE_FULL_DECODE) || (d->width < 256u && d->height < 256u))) {
        status = FP_ERR_UNSUPPORTED_FMT;
        goto cleanup;
      }
      /* Ultra-fast single-pass zero-dc_grid progressive DC path (Ss=0, Se=0, Ah=0, Al<=1, all comps) */
      int max_al = (flags & FP_FLAG_REFINE_PROGRESSIVE_DC) ? 0 : 1;
      if (d->is_progressive && !used_grid && ss == 0 && se == 0 && ah == 0 &&
          al <= max_al && ns == d->num_comps) {
        JpegBits bits;
        jbits_init(&bits, p, end);
        g_fp_last_prog_diag.fast_path_taken = 1;
        status = decode_progressive_dc_direct(d, &bits, scan_comp_idx, al, hist, l1, is_rgb_ids);
        g_fp_last_prog_diag.bytes_consumed = (size_t)(bits.ptr - data);
        break;
      }
      if (d->is_progressive && ss > 0) {
        /* AC scan in Progressive JPEG: stop once all components have exact DC (Al == 0) */
        int all_ready = 1;
        for (int c = 0; c < d->num_comps; ++c) {
          if (!dc_has_first[c] || dc_al[c] > 0) { all_ready = 0; break; }
        }
        if (all_ready) {
          /* Early exit! Skip all remaining progressive AC scan bytes completely! */
          g_fp_last_prog_diag.bytes_consumed = (size_t)(p - data);
          break;
        }
        p = fast_skip_scan_to_marker(p, end);
        g_fp_last_prog_diag.bytes_consumed = (size_t)(p - data);
        continue;
      }

      /* Allocate DC grids on first DC scan */
      if (!used_grid) {
        for (int c = 0; c < d->num_comps; ++c) {
          size_t nblocks = (size_t)d->mcu_w * (size_t)d->comps[c].h_samp *
                           (size_t)d->mcu_h * (size_t)d->comps[c].v_samp;
          if (nblocks == 0 || nblocks > 16000000u) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
          dc_grid[c] = (int16_t*)calloc(nblocks, sizeof(int16_t));
          if (!dc_grid[c]) { status = FP_ERR_ALLOC; goto cleanup; }
        }
        used_grid = 1;
      }

      JpegBits bits;
      jbits_init(&bits, p, end);
      int mcu_todo = d->restart_interval;
      for (int i = 0; i < ns; ++i) d->comps[scan_comp_idx[i]].dc_pred = 0;

      if (ns == 1) {
        /* Non-interleaved scan for one component */
        int c = scan_comp_idx[0];
        JpegComp* comp = &d->comps[c];
        const JpegHuff* dh = &d->dc_huff[comp->dc_id];
        const JpegHuff* ah_tbl = &d->ac_huff[comp->ac_id];
        if ((ah == 0 && !dh->valid) || (!d->is_progressive && !ah_tbl->valid)) {
          status = FP_ERR_CORRUPT_DATA;
          goto cleanup;
        }
        int stride_x = d->mcu_w * comp->h_samp;
        for (int by = 0; by < comp->by; ++by) {
          for (int bx = 0; bx < comp->bx; ++bx) {
            size_t gidx = (size_t)by * (size_t)stride_x + (size_t)bx;
            if (ah == 0) {
              int s = jhuff_decode(&bits, dh);
              if (s < 0 || s > 15) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
              comp->dc_pred += jbits_receive_extend(&bits, s);
              dc_grid[c][gidx] = (int16_t)((uint32_t)comp->dc_pred << al);
              if (!d->is_progressive && se > 0) {
                if (!skip_ac_coeffs(&bits, ah_tbl)) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
              }
            } else {
              /* Progressive DC refinement: 1 bit per block */
              int bit = jbits_get(&bits, 1);
              if (bit) dc_grid[c][gidx] |= (int16_t)(1 << al);
            }
            if (d->restart_interval > 0 && (bx + 1 < comp->bx || by + 1 < comp->by)) {
              if (!handle_restart(d, &bits, &mcu_todo)) break;
            }
          }
        }
        if (ah == 0) dc_has_first[c] = 1;
        if (al < dc_al[c]) dc_al[c] = al;
      } else {
        /* Interleaved progressive DC scan (very common: Ss=0, Se=0, all 3 components) */
        for (int i = 0; i < ns; ++i) {
          int c = scan_comp_idx[i];
          if (ah == 0 && !d->dc_huff[d->comps[c].dc_id].valid) {
            status = FP_ERR_CORRUPT_DATA;
            goto cleanup;
          }
        }
        for (int my = 0; my < d->mcu_h; ++my) {
          for (int mx = 0; mx < d->mcu_w; ++mx) {
            for (int i = 0; i < ns; ++i) {
              int c = scan_comp_idx[i];
              JpegComp* comp = &d->comps[c];
              const JpegHuff* dh = &d->dc_huff[comp->dc_id];
              int stride_x = d->mcu_w * comp->h_samp;
              for (int vy = 0; vy < comp->v_samp; ++vy) {
                int by = my * comp->v_samp + vy;
                for (int hx = 0; hx < comp->h_samp; ++hx) {
                  int bx = mx * comp->h_samp + hx;
                  size_t gidx = (size_t)by * (size_t)stride_x + (size_t)bx;
                  if (ah == 0) {
                    int s = jhuff_decode(&bits, dh);
                    if (s < 0 || s > 15) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
                    comp->dc_pred += jbits_receive_extend(&bits, s);
                    dc_grid[c][gidx] = (int16_t)((uint32_t)comp->dc_pred << al);
                  } else {
                    int bit = jbits_get(&bits, 1);
                    if (bit) dc_grid[c][gidx] |= (int16_t)(1 << al);
                  }
                }
              }
            }
            if (d->restart_interval > 0 && (mx + 1 < d->mcu_w || my + 1 < d->mcu_h)) {
              if (!handle_restart(d, &bits, &mcu_todo)) break;
            }
          }
        }
        for (int i = 0; i < ns; ++i) {
          int c = scan_comp_idx[i];
          if (ah == 0) dc_has_first[c] = 1;
          if (al < dc_al[c]) dc_al[c] = al;
        }
      }

      /* Advance outer marker scanner past entropy data */
      if (bits.hit_marker) {
        /* bits.ptr is right after the marker byte; push back 2 bytes to 0xFF <marker> */
        if (bits.ptr >= data + 2 && bits.ptr[-1] == bits.marker && bits.ptr[-2] == 0xFFu) {
          p = bits.ptr - 2;
        } else {
          p = fast_skip_scan_to_marker(bits.ptr, end);
        }
      } else {
        p = fast_skip_scan_to_marker(bits.ptr, end);
      }

      /* Early exit once all components have exact DC (Al == 0) */
      if (d->is_progressive) {
        g_fp_last_prog_diag.used_dc_grid = 1;
        g_fp_last_prog_diag.bytes_consumed = (size_t)(p - data);
      }
      int all_ready = 1;
      for (int c = 0; c < d->num_comps; ++c) {
        if (!dc_has_first[c] || dc_al[c] > 0) { all_ready = 0; break; }
      }
      if (all_ready) break;
    }
  }

  if (status == FP_OK && !sof_seen) {
    status = FP_ERR_CORRUPT_DATA;
  }

  /* Emit DC grid pixels if we decoded via progressive / multi-scan grid */
  if (status == FP_OK && used_grid) {
    for (int c = 0; c < d->num_comps; ++c) {
      if (!dc_has_first[c] || !d->qvalid[d->comps[c].q_id]) {
        status = FP_ERR_CORRUPT_DATA;
        goto cleanup;
      }
    }
    int max_h = d->max_h;
    int max_v = d->max_v;
    int q0[4];
    for (int c = 0; c < d->num_comps; ++c) {
      q0[c] = (int)d->qtables[d->comps[c].q_id][0];
    }

    for (int my = 0; my < d->mcu_h; ++my) {
      for (int vy = 0; vy < max_v; ++vy) {
        int py = (my * max_v + vy) * 8;
        if ((uint32_t)py >= d->height) continue;
        for (int mx = 0; mx < d->mcu_w; ++mx) {
          for (int hx = 0; hx < max_h; ++hx) {
            int px = (mx * max_h + hx) * 8;
            if ((uint32_t)px >= d->width) continue;

            int cval[4] = {0, 128, 128, 255};
            for (int c = 0; c < d->num_comps; ++c) {
              int hs = d->comps[c].h_samp;
              int vs = d->comps[c].v_samp;
              int bx = mx * hs + (hx * hs) / max_h;
              int by = my * vs + (vy * vs) / max_v;
              int stride_x = d->mcu_w * hs;
              int dc = dc_grid[c][(size_t)by * (size_t)stride_x + (size_t)bx];
              cval[c] = clamp_u8(((dc * q0[c] + 4) >> 3) + 128);
            }
            emit_pixel_color_sink(hist, l1, d->num_comps, d->adobe_transform, is_rgb_ids,
                                  cval[0], cval[1], cval[2], cval[3], 1u);
          }
        }
      }
    }
  }

  if (status == FP_OK && info) {
    info->width = d->width;
    info->height = d->height;
    info->sampled_pixels = l1 ? l1->total_pixels : hist->total_pixels;
    info->format = used_full_idct ? FP_FMT_JPEG_IDCT
                 : (used_sparse_ac ? FP_FMT_JPEG_SPARSE_AC : FP_FMT_JPEG_DC);
  }

cleanup:
  for (int c = 0; c < 4; ++c) {
    if (dc_grid[c]) free(dc_grid[c]);
  }
  free(d);
  return status;
}

int32_t fp_decode_jpeg_to_hist(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpHist* hist,
    FpImageInfo* info) {
  return fp_decode_jpeg_common(data, len, flags, hist, NULL, info);
}

int32_t fp_decode_jpeg_to_l1(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpL1Hist* l1,
    FpImageInfo* info) {
  return fp_decode_jpeg_common(data, len, flags, NULL, l1, info);
}
