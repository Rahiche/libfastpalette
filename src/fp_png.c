#include "fp_internal.h"

#include <stdlib.h>

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#  include <arm_neon.h>
#  define FP_PNG_NEON 1
#elif defined(__SSE2__) || (defined(_MSC_VER) && (defined(_M_X64) || defined(_M_AMD64)))
#  include <emmintrin.h>
#  define FP_PNG_SSE2 1
#endif

/* ================= Fast Bulk-Buffered Zero-Copy IDAT + RFC 1951 Inflate ================= */

#define INF_WIN_SIZE   32768u
#define INF_OUT_CAP    65536u /* 32 KB history + 32 KB linear output chunk */
#define INF_FLUSH_MARK (INF_OUT_CAP - 512u)
#define INF_FAST_BITS  11
#define INF_FAST_SIZE  (1 << INF_FAST_BITS)
#define INF_FAST_MASK  (INF_FAST_SIZE - 1)

typedef struct {
  uint16_t fast[INF_FAST_SIZE]; /* (sym << 4) | len, 0 if > 10 bits */
  uint16_t counts[16];
  uint16_t symbols[288];
  int      max_len;
} InfHuff;

typedef struct {
  /* Chunked IDAT input stream */
  const uint8_t* png_end;
  const uint8_t* chunk_ptr;
  const uint8_t* chunk_end;
  const uint8_t* next_chunk;
  int            eof;

  /* LSB-first 64-bit bit buffer */
  uint64_t       bitbuf;
  int            nbits;

  /* 64 KB linear staging buffer (last 32 KB kept as LZ77 sliding window) */
  uint8_t        out[INF_OUT_CAP];
  uint32_t       out_pos;
  uint32_t       flushed_pos;
} InfStream;

static inline uint32_t read_be32(const uint8_t* p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static inline uint64_t read_le64(const uint8_t* p) {
  uint64_t v;
  memcpy(&v, p, 8);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
  return __builtin_bswap64(v);
#else
  return v;
#endif
}

static int inf_advance_idat(InfStream* s) {
  const uint8_t* p = s->next_chunk;
  while (p + 12 <= s->png_end) {
    uint32_t clen = read_be32(p);
    if (clen > (size_t)(s->png_end - p - 12)) return 0;
    const uint8_t* type = p + 4;
    const uint8_t* payload = p + 8;
    const uint8_t* after = payload + clen + 4;
    if (memcmp(type, "IDAT", 4) == 0) {
      s->chunk_ptr = payload;
      s->chunk_end = payload + clen;
      s->next_chunk = after;
      if (clen > 0) return 1;
      p = after;
      continue;
    }
    if (memcmp(type, "IEND", 4) == 0) {
      s->eof = 1;
      return 0;
    }
    p = after;
  }
  s->eof = 1;
  return 0;
}

static inline int inf_next_byte(InfStream* s) {
  while (s->chunk_ptr >= s->chunk_end) {
    if (!inf_advance_idat(s)) return -1;
  }
  return *s->chunk_ptr++;
}

static void inf_refill_slow(InfStream* s) {
  while (s->nbits <= 56) {
    if (s->chunk_ptr < s->chunk_end) {
      s->bitbuf |= (uint64_t)(*s->chunk_ptr++) << s->nbits;
      s->nbits += 8;
    } else {
      if (!inf_advance_idat(s)) break;
    }
  }
}

static inline void inf_refill(InfStream* s) {
  if (s->chunk_ptr + 8 <= s->chunk_end) {
    uint64_t w = read_le64(s->chunk_ptr);
    s->bitbuf |= w << s->nbits;
    int consumed = (63 - s->nbits) >> 3;
    s->chunk_ptr += consumed;
    s->nbits += consumed << 3;
    return;
  }
  inf_refill_slow(s);
}

static inline uint32_t inf_bits(InfStream* s, int n) {
  if (n == 0) return 0;
  if (s->nbits < n) inf_refill(s);
  uint32_t v = (uint32_t)(s->bitbuf & ((1ULL << n) - 1ULL));
  s->bitbuf >>= n;
  s->nbits -= n;
  return v;
}

static inline uint32_t bitrev(uint32_t code, int len) {
  uint32_t r = 0;
  for (int i = 0; i < len; ++i) {
    r = (r << 1) | (code & 1u);
    code >>= 1;
  }
  return r;
}

static int inf_build_huff(InfHuff* h, const uint8_t* lengths, int num_syms) {
  memset(h, 0, sizeof(*h));
  uint16_t offs[16];
  int max_len = 0;
  for (int i = 0; i < num_syms; ++i) {
    int l = lengths[i];
    if (l > 15) return 0;
    if (l > 0) {
      h->counts[l]++;
      if (l > max_len) max_len = l;
    }
  }
  h->max_len = max_len;
  if (max_len == 0) return 1;

  int left = 1;
  for (int l = 1; l <= 15; ++l) {
    left <<= 1;
    left -= h->counts[l];
    if (left < 0) return 0;
  }

  uint16_t sum = 0;
  for (int l = 1; l <= 15; ++l) {
    offs[l] = sum;
    sum = (uint16_t)(sum + h->counts[l]);
  }
  for (int i = 0; i < num_syms; ++i) {
    int l = lengths[i];
    if (l > 0) {
      h->symbols[offs[l]++] = (uint16_t)i;
    }
  }

  uint32_t code = 0;
  int sym_idx = 0;
  for (int l = 1; l <= 15; ++l) {
    int cnt = h->counts[l];
    if (l <= INF_FAST_BITS) {
      uint32_t step = 1u << l;
      for (int i = 0; i < cnt; ++i) {
        uint16_t sym = h->symbols[sym_idx++];
        uint16_t entry = (uint16_t)((sym << 4) | (uint16_t)l);
        uint32_t rev = bitrev(code, l);
        for (uint32_t f = rev; f < INF_FAST_SIZE; f += step) {
          h->fast[f] = entry;
        }
        code++;
      }
    } else {
      sym_idx += cnt;
      code += (uint32_t)cnt;
    }
    code <<= 1;
  }
  return 1;
}

static inline int inf_decode(InfStream* s, const InfHuff* h) {
  if (s->nbits < 15) inf_refill(s);
  uint16_t entry = h->fast[s->bitbuf & INF_FAST_MASK];
  if (entry != 0u) {
    int len = entry & 15;
    if (s->nbits < len) return -1;
    s->bitbuf >>= len;
    s->nbits -= len;
    return entry >> 4;
  }
  int code = 0;
  int first = 0;
  int index = 0;
  for (int len = 1; len <= h->max_len; ++len) {
    if (s->nbits < 1) {
      inf_refill(s);
      if (s->nbits < 1) return -1;
    }
    code |= (int)(s->bitbuf & 1ULL);
    s->bitbuf >>= 1;
    s->nbits -= 1;
    int cnt = h->counts[len];
    if (code - cnt < first) {
      return h->symbols[index + (code - first)];
    }
    index += cnt;
    first += cnt;
    first <<= 1;
    code <<= 1;
  }
  return -1;
}

static const uint16_t kLenBase[29] = {
  3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
  35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};
static const uint8_t kLenExtra[29] = {
  0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
  3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};
static const uint16_t kDistBase[30] = {
  1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
  257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
};
static const uint8_t kDistExtra[30] = {
  0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
  7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};
static const uint8_t kCodeLenOrder[19] = {
  16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
};

/* ================= Streaming SIMD PNG Unfilter + Fused Histogram ================= */

typedef struct {
  uint32_t width;
  uint32_t height;
  uint8_t  bit_depth;
  uint8_t  color_type;
  uint8_t  interlace;
  uint32_t flags;

  uint8_t  plte[256 * 3];
  int      plte_count;
  uint8_t  trns_alpha[256];
  int      has_trns;
  uint16_t trns_r, trns_g, trns_b;

  uint32_t plte_counts[256];

  int      pass;
  uint32_t pass_w;
  uint32_t pass_h;
  uint32_t pass_y;
  size_t   row_bytes;
  uint32_t bpp;
  size_t   row_pos;       /* 0 = waiting for filter byte, 1..row_bytes+1 */
  uint8_t  cur_filter;
  uint32_t sample_stride; /* 1 for <= 512x512, 2 for 1080p, 4 for 4K -> still >500k pixels! */

  uint8_t* prev_row;
  uint8_t* cur_row;
  size_t   row_cap;

  FpHist*   hist;
  FpL1Hist* l1;
  int       done;
  int       error;
} PngRowSink;

static const uint8_t kAdam7X0[7] = {0, 4, 0, 2, 0, 1, 0};
static const uint8_t kAdam7Y0[7] = {0, 0, 4, 0, 2, 0, 1};
static const uint8_t kAdam7DX[7] = {8, 8, 4, 4, 2, 2, 1};
static const uint8_t kAdam7DY[7] = {8, 8, 8, 4, 4, 2, 2};

static int png_channels(uint8_t color_type) {
  switch (color_type) {
    case 0: return 1;
    case 2: return 3;
    case 3: return 1;
    case 4: return 2;
    case 6: return 4;
    default: return 0;
  }
}

static void png_setup_pass(PngRowSink* p) {
  int ch = png_channels(p->color_type);
  if (p->interlace == 0) {
    if (p->pass > 0) { p->done = 1; return; }
    p->pass_w = p->width;
    p->pass_h = p->height;
  } else {
    while (p->pass < 7) {
      uint32_t x0 = kAdam7X0[p->pass], dx = kAdam7DX[p->pass];
      uint32_t y0 = kAdam7Y0[p->pass], dy = kAdam7DY[p->pass];
      p->pass_w = (p->width > x0) ? ((p->width - x0 + dx - 1u) / dx) : 0u;
      p->pass_h = (p->height > y0) ? ((p->height - y0 + dy - 1u) / dy) : 0u;
      if (p->pass_w > 0 && p->pass_h > 0) break;
      p->pass++;
    }
    if (p->pass >= 7) { p->done = 1; return; }
  }
  uint64_t bits_per_row = (uint64_t)p->pass_w * (uint64_t)ch * (uint64_t)p->bit_depth;
  p->row_bytes = (size_t)((bits_per_row + 7ULL) >> 3);
  p->bpp = (uint32_t)((ch * p->bit_depth + 7) >> 3);
  if (p->bpp < 1u) p->bpp = 1u;
  p->pass_y = 0;
  p->row_pos = 0;
  memset(p->prev_row, 0, p->row_bytes);
}

static inline uint8_t paeth_predictor(int a, int b, int c) {
  int p = a + b - c;
  int pa = p > a ? p - a : a - p;
  int pb = p > b ? p - b : b - p;
  int pc = p > c ? p - c : c - p;
  if (pa <= pb && pa <= pc) return (uint8_t)a;
  if (pb <= pc) return (uint8_t)b;
  return (uint8_t)c;
}

#if defined(FP_PNG_NEON)
static inline uint8x8_t neon_paeth_u8(uint8x8_t a, uint8x8_t b, uint8x8_t c) {
  int16x8_t a16 = vreinterpretq_s16_u16(vmovl_u8(a));
  int16x8_t b16 = vreinterpretq_s16_u16(vmovl_u8(b));
  int16x8_t c16 = vreinterpretq_s16_u16(vmovl_u8(c));
  int16x8_t pa = vabdq_s16(b16, c16);               /* |p - a| = |b - c| */
  int16x8_t pb = vabdq_s16(a16, c16);               /* |p - b| = |a - c| */
  int16x8_t pc = vabsq_s16(vsubq_s16(vaddq_s16(a16, b16), vaddq_s16(c16, c16))); /* |a + b - 2c| */
  uint16x8_t use_a = vandq_u16(vcleq_s16(pa, pb), vcleq_s16(pa, pc));
  uint16x8_t use_b = vcleq_s16(pb, pc);
  int16x8_t bc = vbslq_s16(use_b, b16, c16);
  int16x8_t res = vbslq_s16(use_a, a16, bc);
  return vqmovun_s16(res);
}
#endif

static void png_unfilter_row(uint8_t filter, uint8_t* cur, const uint8_t* prev, size_t n, uint32_t bpp) {
  switch (filter) {
    case 0: /* None */
      break;
    case 1: /* Sub */
      if (bpp == 4u) {
#if defined(FP_PNG_NEON)
        uint8x8_t a = vdup_n_u8(0);
        for (size_t i = 0; i + 4 <= n; i += 4) {
          uint32_t v;
          memcpy(&v, cur + i, 4);
          a = vadd_u8(vreinterpret_u8_u32(vdup_n_u32(v)), a);
          uint32_t out = vget_lane_u32(vreinterpret_u32_u8(a), 0);
          memcpy(cur + i, &out, 4);
        }
#else
        for (size_t i = 4; i < n; i += 4) {
          cur[i]     = (uint8_t)(cur[i]     + cur[i - 4]);
          cur[i + 1] = (uint8_t)(cur[i + 1] + cur[i - 3]);
          cur[i + 2] = (uint8_t)(cur[i + 2] + cur[i - 2]);
          cur[i + 3] = (uint8_t)(cur[i + 3] + cur[i - 1]);
        }
#endif
      } else if (bpp == 3u) {
#if defined(FP_PNG_NEON)
        uint8x8_t a = vdup_n_u8(0);
        size_t i = 0;
        for (; i + 4 <= n; i += 3) {
          uint32_t v;
          memcpy(&v, cur + i, 4);
          a = vadd_u8(vreinterpret_u8_u32(vdup_n_u32(v)), a);
          uint32_t out = vget_lane_u32(vreinterpret_u32_u8(a), 0);
          cur[i]     = (uint8_t)(out & 0xFFu);
          cur[i + 1] = (uint8_t)((out >> 8) & 0xFFu);
          cur[i + 2] = (uint8_t)((out >> 16) & 0xFFu);
        }
        for (; i < n; ++i) {
          if (i >= 3) cur[i] = (uint8_t)(cur[i] + cur[i - 3]);
        }
#else
        for (size_t i = 3; i < n; i += 3) {
          cur[i]     = (uint8_t)(cur[i]     + cur[i - 3]);
          cur[i + 1] = (uint8_t)(cur[i + 1] + cur[i - 2]);
          cur[i + 2] = (uint8_t)(cur[i + 2] + cur[i - 1]);
        }
#endif
      } else {
        for (size_t i = bpp; i < n; ++i) {
          cur[i] = (uint8_t)(cur[i] + cur[i - bpp]);
        }
      }
      break;
    case 2: { /* Up — 16-byte SIMD vector add! */
      size_t i = 0;
#if defined(FP_PNG_NEON)
      for (; i + 16 <= n; i += 16) {
        vst1q_u8(cur + i, vaddq_u8(vld1q_u8(cur + i), vld1q_u8(prev + i)));
      }
#elif defined(FP_PNG_SSE2)
      for (; i + 16 <= n; i += 16) {
        _mm_storeu_si128((__m128i*)(cur + i),
            _mm_add_epi8(_mm_loadu_si128((const __m128i*)(cur + i)),
                         _mm_loadu_si128((const __m128i*)(prev + i))));
      }
#endif
      for (; i < n; ++i) {
        cur[i] = (uint8_t)(cur[i] + prev[i]);
      }
      break;
    }
    case 3: /* Average */
      if (bpp == 4u) {
#if defined(FP_PNG_NEON)
        uint8x8_t a = vdup_n_u8(0);
        for (size_t i = 0; i + 4 <= n; i += 4) {
          uint32_t vc, vp;
          memcpy(&vc, cur + i, 4);
          memcpy(&vp, prev + i, 4);
          uint8x8_t b = vreinterpret_u8_u32(vdup_n_u32(vp));
          uint8x8_t avg = vhadd_u8(a, b);
          a = vadd_u8(vreinterpret_u8_u32(vdup_n_u32(vc)), avg);
          uint32_t out = vget_lane_u32(vreinterpret_u32_u8(a), 0);
          memcpy(cur + i, &out, 4);
        }
#else
        for (size_t i = 0; i < 4 && i < n; ++i) cur[i] = (uint8_t)(cur[i] + (prev[i] >> 1));
        for (size_t i = 4; i < n; i += 4) {
          cur[i]     = (uint8_t)(cur[i]     + (((int)cur[i - 4] + (int)prev[i])     >> 1));
          cur[i + 1] = (uint8_t)(cur[i + 1] + (((int)cur[i - 3] + (int)prev[i + 1]) >> 1));
          cur[i + 2] = (uint8_t)(cur[i + 2] + (((int)cur[i - 2] + (int)prev[i + 2]) >> 1));
          cur[i + 3] = (uint8_t)(cur[i + 3] + (((int)cur[i - 1] + (int)prev[i + 3]) >> 1));
        }
#endif
      } else if (bpp == 3u) {
#if defined(FP_PNG_NEON)
        uint8x8_t a = vdup_n_u8(0);
        size_t i = 0;
        for (; i + 4 <= n; i += 3) {
          uint32_t vc, vp;
          memcpy(&vc, cur + i, 4);
          memcpy(&vp, prev + i, 4);
          uint8x8_t b = vreinterpret_u8_u32(vdup_n_u32(vp));
          a = vadd_u8(vreinterpret_u8_u32(vdup_n_u32(vc)), vhadd_u8(a, b));
          uint32_t out = vget_lane_u32(vreinterpret_u32_u8(a), 0);
          cur[i]     = (uint8_t)(out & 0xFFu);
          cur[i + 1] = (uint8_t)((out >> 8) & 0xFFu);
          cur[i + 2] = (uint8_t)((out >> 16) & 0xFFu);
        }
        for (; i < n; ++i) {
          int left = (i >= 3) ? (int)cur[i - 3] : 0;
          cur[i] = (uint8_t)(cur[i] + ((left + (int)prev[i]) >> 1));
        }
#else
        for (size_t i = 0; i < 3 && i < n; ++i) cur[i] = (uint8_t)(cur[i] + (prev[i] >> 1));
        for (size_t i = 3; i < n; ++i) cur[i] = (uint8_t)(cur[i] + (((int)cur[i - 3] + (int)prev[i]) >> 1));
#endif
      } else {
        for (size_t i = 0; i < bpp && i < n; ++i) cur[i] = (uint8_t)(cur[i] + (prev[i] >> 1));
        for (size_t i = bpp; i < n; ++i) {
          cur[i] = (uint8_t)(cur[i] + (((int)cur[i - bpp] + (int)prev[i]) >> 1));
        }
      }
      break;
    case 4: /* Paeth */
      if (bpp == 4u) {
#if defined(FP_PNG_NEON)
        uint8x8_t a = vdup_n_u8(0);
        uint8x8_t c = vdup_n_u8(0);
        for (size_t i = 0; i + 4 <= n; i += 4) {
          uint32_t vc, vp;
          memcpy(&vc, cur + i, 4);
          memcpy(&vp, prev + i, 4);
          uint8x8_t b = vreinterpret_u8_u32(vdup_n_u32(vp));
          uint8x8_t pred = neon_paeth_u8(a, b, c);
          a = vadd_u8(vreinterpret_u8_u32(vdup_n_u32(vc)), pred);
          c = b;
          uint32_t out = vget_lane_u32(vreinterpret_u32_u8(a), 0);
          memcpy(cur + i, &out, 4);
        }
#else
        for (size_t i = 0; i < 4 && i < n; ++i) cur[i] = (uint8_t)(cur[i] + prev[i]);
        for (size_t i = 4; i < n; i += 4) {
          cur[i]     = (uint8_t)(cur[i]     + paeth_predictor(cur[i - 4], prev[i],     prev[i - 4]));
          cur[i + 1] = (uint8_t)(cur[i + 1] + paeth_predictor(cur[i - 3], prev[i + 1], prev[i - 3]));
          cur[i + 2] = (uint8_t)(cur[i + 2] + paeth_predictor(cur[i - 2], prev[i + 2], prev[i - 2]));
          cur[i + 3] = (uint8_t)(cur[i + 3] + paeth_predictor(cur[i - 1], prev[i + 3], prev[i - 1]));
        }
#endif
      } else if (bpp == 3u) {
#if defined(FP_PNG_NEON)
        uint8x8_t a = vdup_n_u8(0);
        uint8x8_t c = vdup_n_u8(0);
        size_t i = 0;
        for (; i + 4 <= n; i += 3) {
          uint32_t vc, vp;
          memcpy(&vc, cur + i, 4);
          memcpy(&vp, prev + i, 4);
          uint8x8_t b = vreinterpret_u8_u32(vdup_n_u32(vp));
          uint8x8_t pred = neon_paeth_u8(a, b, c);
          a = vadd_u8(vreinterpret_u8_u32(vdup_n_u32(vc)), pred);
          c = b;
          uint32_t out = vget_lane_u32(vreinterpret_u32_u8(a), 0);
          cur[i]     = (uint8_t)(out & 0xFFu);
          cur[i + 1] = (uint8_t)((out >> 8) & 0xFFu);
          cur[i + 2] = (uint8_t)((out >> 16) & 0xFFu);
        }
        for (; i < n; ++i) {
          int left = (i >= 3) ? cur[i - 3] : 0;
          int ul = (i >= 3) ? prev[i - 3] : 0;
          cur[i] = (uint8_t)(cur[i] + paeth_predictor(left, prev[i], ul));
        }
#else
        for (size_t i = 0; i < 3 && i < n; ++i) cur[i] = (uint8_t)(cur[i] + prev[i]);
        for (size_t i = 3; i < n; i += 3) {
          cur[i]     = (uint8_t)(cur[i]     + paeth_predictor(cur[i - 3], prev[i],     prev[i - 3]));
          cur[i + 1] = (uint8_t)(cur[i + 1] + paeth_predictor(cur[i - 2], prev[i + 1], prev[i - 2]));
          cur[i + 2] = (uint8_t)(cur[i + 2] + paeth_predictor(cur[i - 1], prev[i + 2], prev[i - 1]));
        }
#endif
      } else {
        for (size_t i = 0; i < bpp && i < n; ++i) cur[i] = (uint8_t)(cur[i] + prev[i]);
        for (size_t i = bpp; i < n; ++i) {
          cur[i] = (uint8_t)(cur[i] + paeth_predictor(cur[i - bpp], prev[i], prev[i - bpp]));
        }
      }
      break;
    default:
      break;
  }
}

static inline void png_emit_rgb(PngRowSink* p, uint8_t r, uint8_t g, uint8_t b) {
  if (p->l1) fp_l1_add_rgb(p->l1, r, g, b);
  else fp_hist_add_rgb(p->hist, r, g, b);
}

static void png_accumulate_row(PngRowSink* p) {
  const uint8_t* row = p->cur_row;
  uint32_t w = p->pass_w;
  uint32_t stride = p->sample_stride;
  uint32_t x0 = 0;
  if (stride > 1u) {
    /* A fixed grid samples the same phase of repeating artwork. Take one
     * pixel per full stride x stride tile, using a different column of tiles
     * on each row. Cycle through all pixel phases over stride² rows. */
    uint32_t lane = p->pass_y % stride;
    uint32_t band = p->pass_y / stride;
    uint32_t cycle = band / stride;
    uint32_t tile = (lane + cycle) % stride;
    uint32_t phase = (band + lane + cycle / stride) % stride;
    x0 = tile * stride + phase;
    stride *= stride;
  }
  int ignore_alpha = (p->flags & FP_FLAG_IGNORE_TRANSPARENT) ? 1 : 0;
  FpL1Hist* l1 = p->l1;
  FpHist* h = p->hist;

  if (p->color_type == 6 && p->bit_depth == 8) {
    size_t step_b = (size_t)stride * 4u;
    size_t end_b = (size_t)w * 4u;
    if (l1) {
      if (ignore_alpha) {
        for (size_t off = (size_t)x0 * 4u; off < end_b; off += step_b) {
          if (row[off + 3] < 128u) continue;
          fp_l1_add_rgb(l1, row[off], row[off + 1], row[off + 2]);
        }
      } else {
        for (size_t off = (size_t)x0 * 4u; off < end_b; off += step_b) {
          fp_l1_add_rgb(l1, row[off], row[off + 1], row[off + 2]);
        }
      }
    } else if (ignore_alpha) {
      for (size_t off = (size_t)x0 * 4u; off < end_b; off += step_b) {
        if (row[off + 3] < 128u) continue;
        fp_hist_add_rgb(h, row[off], row[off + 1], row[off + 2]);
      }
    } else {
      for (size_t off = (size_t)x0 * 4u; off < end_b; off += step_b) {
        fp_hist_add_rgb(h, row[off], row[off + 1], row[off + 2]);
      }
    }
  } else if (p->color_type == 2 && p->bit_depth == 8) {
    size_t step_b = (size_t)stride * 3u;
    size_t end_b = (size_t)w * 3u;
    if (l1) {
      if (ignore_alpha && p->has_trns) {
        uint8_t tr = (uint8_t)p->trns_r, tg = (uint8_t)p->trns_g, tb = (uint8_t)p->trns_b;
        for (size_t off = (size_t)x0 * 3u; off < end_b; off += step_b) {
          if (row[off] == tr && row[off + 1] == tg && row[off + 2] == tb) continue;
          fp_l1_add_rgb(l1, row[off], row[off + 1], row[off + 2]);
        }
      } else {
        for (size_t off = (size_t)x0 * 3u; off < end_b; off += step_b) {
          fp_l1_add_rgb(l1, row[off], row[off + 1], row[off + 2]);
        }
      }
    } else if (ignore_alpha && p->has_trns) {
      uint8_t tr = (uint8_t)p->trns_r, tg = (uint8_t)p->trns_g, tb = (uint8_t)p->trns_b;
      for (size_t off = (size_t)x0 * 3u; off < end_b; off += step_b) {
        if (row[off] == tr && row[off + 1] == tg && row[off + 2] == tb) continue;
        fp_hist_add_rgb(h, row[off], row[off + 1], row[off + 2]);
      }
    } else {
      for (size_t off = (size_t)x0 * 3u; off < end_b; off += step_b) {
        fp_hist_add_rgb(h, row[off], row[off + 1], row[off + 2]);
      }
    }
  } else if (p->color_type == 3) {
    if (p->bit_depth == 8) {
      for (uint32_t x = x0; x < w; x += stride) p->plte_counts[row[x]]++;
    } else if (p->bit_depth == 4) {
      for (uint32_t x = x0; x < w; x += stride) {
        uint8_t b = row[x >> 1];
        uint8_t idx = (x & 1u) ? (b & 0x0Fu) : (b >> 4);
        p->plte_counts[idx]++;
      }
    } else if (p->bit_depth == 2) {
      for (uint32_t x = x0; x < w; x += stride) {
        uint8_t b = row[x >> 2];
        uint8_t idx = (b >> (6 - 2 * (x & 3u))) & 3u;
        p->plte_counts[idx]++;
      }
    } else if (p->bit_depth == 1) {
      for (uint32_t x = x0; x < w; x += stride) {
        uint8_t idx = (row[x >> 3] >> (7 - (x & 7u))) & 1u;
        p->plte_counts[idx]++;
      }
    }
  } else if (p->color_type == 0) {
    if (p->bit_depth == 8) {
      for (uint32_t x = x0; x < w; x += stride) {
        uint8_t v = row[x];
        if (ignore_alpha && p->has_trns && v == (uint8_t)p->trns_r) continue;
        png_emit_rgb(p, v, v, v);
      }
    } else if (p->bit_depth == 16) {
      for (uint32_t x = x0; x < w; x += stride) {
        uint16_t v16 = (uint16_t)((row[x * 2] << 8) | row[x * 2 + 1]);
        if (ignore_alpha && p->has_trns && v16 == p->trns_r) continue;
        uint8_t v = (uint8_t)(v16 >> 8);
        png_emit_rgb(p, v, v, v);
      }
    } else {
      int mask = (1 << p->bit_depth) - 1;
      int scale = 255 / mask;
      int ppb = 8 / p->bit_depth;
      for (uint32_t x = x0; x < w; x += stride) {
        uint8_t b = row[x / (uint32_t)ppb];
        int shift = 8 - p->bit_depth * (int)(x % (uint32_t)ppb + 1u);
        uint8_t raw = (uint8_t)((b >> shift) & mask);
        if (ignore_alpha && p->has_trns && raw == p->trns_r) continue;
        uint8_t v = (uint8_t)(raw * scale);
        png_emit_rgb(p, v, v, v);
      }
    }
  } else if (p->color_type == 4) {
    if (p->bit_depth == 8) {
      for (uint32_t x = x0; x < w; x += stride) {
        uint8_t v = row[x * 2];
        uint8_t a = row[x * 2 + 1];
        if (ignore_alpha && a < 128u) continue;
        png_emit_rgb(p, v, v, v);
      }
    } else if (p->bit_depth == 16) {
      for (uint32_t x = x0; x < w; x += stride) {
        uint8_t v = row[x * 4];
        uint8_t a = row[x * 4 + 2];
        if (ignore_alpha && a < 128u) continue;
        png_emit_rgb(p, v, v, v);
      }
    }
  } else if (p->color_type == 2 && p->bit_depth == 16) {
    for (uint32_t x = x0; x < w; x += stride) {
      const uint8_t* px = row + (size_t)x * 6u;
      if (ignore_alpha && p->has_trns) {
        uint16_t r16 = (uint16_t)((px[0] << 8) | px[1]);
        uint16_t g16 = (uint16_t)((px[2] << 8) | px[3]);
        uint16_t b16 = (uint16_t)((px[4] << 8) | px[5]);
        if (r16 == p->trns_r && g16 == p->trns_g && b16 == p->trns_b) continue;
      }
      png_emit_rgb(p, px[0], px[2], px[4]);
    }
  } else if (p->color_type == 6 && p->bit_depth == 16) {
    for (uint32_t x = x0; x < w; x += stride) {
      const uint8_t* px = row + (size_t)x * 8u;
      if (ignore_alpha && px[6] < 128u) continue;
      png_emit_rgb(p, px[0], px[2], px[4]);
    }
  }
}

/* Bulk chunk ingestion: copies whole scanlines with memcpy instead of byte-by-byte calls! */
static void png_feed_chunk(PngRowSink* p, const uint8_t* src, size_t len) {
  while (len > 0 && !p->done && !p->error) {
    if (p->row_pos == 0u) {
      uint8_t f = *src++;
      len--;
      if (f > 4u) { p->error = 1; return; }
      p->cur_filter = f;
      p->row_pos = 1u;
      if (len == 0) break;
    }
    size_t already = p->row_pos - 1u;
    size_t need = p->row_bytes - already;
    size_t take = len < need ? len : need;
    memcpy(p->cur_row + already, src, take);
    src += take;
    len -= take;
    p->row_pos += take;

    if (p->row_pos == p->row_bytes + 1u) {
      png_unfilter_row(p->cur_filter, p->cur_row, p->prev_row, p->row_bytes, p->bpp);
      png_accumulate_row(p);
      uint8_t* tmp = p->prev_row;
      p->prev_row = p->cur_row;
      p->cur_row = tmp;
      p->row_pos = 0u;
      p->pass_y++;
      if (p->pass_y >= p->pass_h) {
        p->pass++;
        png_setup_pass(p);
      }
    }
  }
}

static void inf_flush_and_slide(InfStream* s, PngRowSink* sink) {
  if (s->out_pos > s->flushed_pos) {
    png_feed_chunk(sink, s->out + s->flushed_pos, (size_t)(s->out_pos - s->flushed_pos));
    s->flushed_pos = s->out_pos;
  }
  if (s->out_pos > INF_WIN_SIZE) {
    uint32_t keep = INF_WIN_SIZE;
    memmove(s->out, s->out + s->out_pos - keep, keep);
    s->out_pos = keep;
    s->flushed_pos = keep;
  }
}

static int inf_run(InfStream* s, PngRowSink* sink) {
  int cmf = inf_next_byte(s);
  int flg = inf_next_byte(s);
  if (cmf < 0 || flg < 0) return FP_ERR_CORRUPT_DATA;
  if ((cmf & 0x0F) != 8 || ((cmf << 8) + flg) % 31 != 0) return FP_ERR_CORRUPT_DATA;
  if (flg & 0x20) return FP_ERR_UNSUPPORTED_FMT;

  InfHuff lit_huff, dist_huff, code_huff;
  int final_block = 0;

  while (!final_block && !sink->done && !sink->error) {
    final_block = (int)inf_bits(s, 1);
    int btype = (int)inf_bits(s, 2);

    if (btype == 0) {
      int drop = s->nbits & 7;
      s->bitbuf >>= drop;
      s->nbits -= drop;
      uint32_t blen = inf_bits(s, 16);
      uint32_t bnlen = inf_bits(s, 16);
      if ((blen ^ 0xFFFFu) != bnlen) return FP_ERR_CORRUPT_DATA;
      for (uint32_t i = 0; i < blen; ++i) {
        s->out[s->out_pos++] = (uint8_t)inf_bits(s, 8);
        if (s->out_pos >= INF_FLUSH_MARK) {
          inf_flush_and_slide(s, sink);
          if (sink->done || sink->error) break;
        }
      }
    } else if (btype == 1 || btype == 2) {
      if (btype == 1) {
        uint8_t ll[288], dl[32];
        for (int i = 0; i <= 143; ++i) ll[i] = 8;
        for (int i = 144; i <= 255; ++i) ll[i] = 9;
        for (int i = 256; i <= 279; ++i) ll[i] = 7;
        for (int i = 280; i <= 287; ++i) ll[i] = 8;
        for (int i = 0; i < 32; ++i) dl[i] = 5;
        if (!inf_build_huff(&lit_huff, ll, 288) || !inf_build_huff(&dist_huff, dl, 32)) {
          return FP_ERR_CORRUPT_DATA;
        }
      } else {
        int hlit = (int)inf_bits(s, 5) + 257;
        int hdist = (int)inf_bits(s, 5) + 1;
        int hclen = (int)inf_bits(s, 4) + 4;
        if (hlit > 286 || hdist > 30) return FP_ERR_CORRUPT_DATA;

        uint8_t cl[19];
        memset(cl, 0, sizeof(cl));
        for (int i = 0; i < hclen; ++i) {
          cl[kCodeLenOrder[i]] = (uint8_t)inf_bits(s, 3);
        }
        if (!inf_build_huff(&code_huff, cl, 19)) return FP_ERR_CORRUPT_DATA;

        uint8_t lengths[320];
        int total = hlit + hdist;
        int idx = 0;
        while (idx < total) {
          int sym = inf_decode(s, &code_huff);
          if (sym < 0) return FP_ERR_CORRUPT_DATA;
          if (sym < 16) {
            lengths[idx++] = (uint8_t)sym;
          } else if (sym == 16) {
            if (idx == 0) return FP_ERR_CORRUPT_DATA;
            int rep = (int)inf_bits(s, 2) + 3;
            uint8_t prev = lengths[idx - 1];
            if (idx + rep > total) return FP_ERR_CORRUPT_DATA;
            while (rep--) lengths[idx++] = prev;
          } else if (sym == 17) {
            int rep = (int)inf_bits(s, 3) + 3;
            if (idx + rep > total) return FP_ERR_CORRUPT_DATA;
            while (rep--) lengths[idx++] = 0;
          } else if (sym == 18) {
            int rep = (int)inf_bits(s, 7) + 11;
            if (idx + rep > total) return FP_ERR_CORRUPT_DATA;
            while (rep--) lengths[idx++] = 0;
          } else {
            return FP_ERR_CORRUPT_DATA;
          }
        }
        if (!inf_build_huff(&lit_huff, lengths, hlit) ||
            !inf_build_huff(&dist_huff, lengths + hlit, hdist)) {
          return FP_ERR_CORRUPT_DATA;
        }
      }

      /* Fast linear LZ77 inflate loop (register-pinned bitbuf/nbits/out_pos + bulk memcpy!) */
      uint8_t* out = s->out;
      uint32_t out_pos = s->out_pos;
      uint64_t bitbuf = s->bitbuf;
      int nbits = s->nbits;
      const uint16_t* lit_fast = lit_huff.fast;
      const uint16_t* dist_fast = dist_huff.fast;
      for (;;) {
        if (out_pos >= INF_FLUSH_MARK) {
          s->out_pos = out_pos;
          s->bitbuf = bitbuf;
          s->nbits = nbits;
          inf_flush_and_slide(s, sink);
          out_pos = s->out_pos;
          if (sink->done || sink->error) break;
        }
        if (nbits < 15) {
          s->bitbuf = bitbuf;
          s->nbits = nbits;
          inf_refill(s);
          bitbuf = s->bitbuf;
          nbits = s->nbits;
        }
        int sym;
        uint16_t le = lit_fast[bitbuf & INF_FAST_MASK];
        if (le != 0u) {
          int llen = le & 15;
          if (nbits < llen) return FP_ERR_CORRUPT_DATA;
          bitbuf >>= llen;
          nbits -= llen;
          sym = le >> 4;
        } else {
          s->bitbuf = bitbuf;
          s->nbits = nbits;
          sym = inf_decode(s, &lit_huff);
          bitbuf = s->bitbuf;
          nbits = s->nbits;
        }
        if (sym < 0) return FP_ERR_CORRUPT_DATA;
        if (sym < 256) {
          out[out_pos++] = (uint8_t)sym;
        } else if (sym == 256) {
          break;
        } else {
          int li = sym - 257;
          if (li < 0 || li >= 29) return FP_ERR_CORRUPT_DATA;
          int lextra = kLenExtra[li];
          uint32_t match_len = (uint32_t)kLenBase[li];
          if (lextra > 0) {
            if (nbits < lextra) {
              s->bitbuf = bitbuf; s->nbits = nbits;
              inf_refill(s);
              bitbuf = s->bitbuf; nbits = s->nbits;
            }
            match_len += (uint32_t)(bitbuf & ((1ULL << lextra) - 1ULL));
            bitbuf >>= lextra;
            nbits -= lextra;
          }
          if (nbits < 15) {
            s->bitbuf = bitbuf; s->nbits = nbits;
            inf_refill(s);
            bitbuf = s->bitbuf; nbits = s->nbits;
          }
          int di;
          uint16_t de = dist_fast[bitbuf & INF_FAST_MASK];
          if (de != 0u) {
            int dlen = de & 15;
            if (nbits < dlen) return FP_ERR_CORRUPT_DATA;
            bitbuf >>= dlen;
            nbits -= dlen;
            di = de >> 4;
          } else {
            s->bitbuf = bitbuf; s->nbits = nbits;
            di = inf_decode(s, &dist_huff);
            bitbuf = s->bitbuf; nbits = s->nbits;
          }
          if (di < 0 || di >= 30) return FP_ERR_CORRUPT_DATA;
          int dextra = kDistExtra[di];
          uint32_t dist = (uint32_t)kDistBase[di];
          if (dextra > 0) {
            if (nbits < dextra) {
              s->bitbuf = bitbuf; s->nbits = nbits;
              inf_refill(s);
              bitbuf = s->bitbuf; nbits = s->nbits;
            }
            dist += (uint32_t)(bitbuf & ((1ULL << dextra) - 1ULL));
            bitbuf >>= dextra;
            nbits -= dextra;
          }
          if (dist == 0u || dist > out_pos) return FP_ERR_CORRUPT_DATA;

          uint8_t* dst = out + out_pos;
          const uint8_t* src = dst - dist;
          if (dist >= match_len) {
            memcpy(dst, src, match_len);
          } else if (dist == 1u) {
            memset(dst, src[0], match_len);
          } else {
            for (uint32_t k = 0; k < match_len; ++k) dst[k] = src[k];
          }
          out_pos += match_len;
        }
      }
      s->out_pos = out_pos;
      s->bitbuf = bitbuf;
      s->nbits = nbits;
    } else {
      return FP_ERR_CORRUPT_DATA;
    }
  }

  /* Flush remaining output bytes */
  if (s->out_pos > s->flushed_pos && !sink->done && !sink->error) {
    png_feed_chunk(sink, s->out + s->flushed_pos, (size_t)(s->out_pos - s->flushed_pos));
  }
  return sink->error ? FP_ERR_CORRUPT_DATA : FP_OK;
}

static int32_t fp_decode_png_common(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpHist* hist,
    FpL1Hist* l1,
    FpImageInfo* info) {
  static const uint8_t kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  if (!data || len < 33 || memcmp(data, kPngSig, 8) != 0) {
    return FP_ERR_UNSUPPORTED_FMT;
  }

  PngRowSink* sink = (PngRowSink*)calloc(1, sizeof(PngRowSink));
  InfStream* inf = (InfStream*)calloc(1, sizeof(InfStream));
  if (!sink || !inf) {
    free(sink);
    free(inf);
    return FP_ERR_ALLOC;
  }

  memset(sink->trns_alpha, 255, sizeof(sink->trns_alpha));
  sink->flags = flags;
  sink->hist = hist;
  sink->l1 = l1;

  const uint8_t* p = data + 8;
  const uint8_t* end = data + len;
  const uint8_t* first_idat = NULL;
  int ihdr_seen = 0;
  int32_t status = FP_OK;

  while (p + 12 <= end) {
    uint32_t clen = read_be32(p);
    if (clen > (size_t)(end - p - 12)) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
    const uint8_t* type = p + 4;
    const uint8_t* payload = p + 8;
    const uint8_t* after = payload + clen + 4;

    if (memcmp(type, "IHDR", 4) == 0) {
      if (clen < 13) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
      sink->width = read_be32(payload);
      sink->height = read_be32(payload + 4);
      sink->bit_depth = payload[8];
      sink->color_type = payload[9];
      uint8_t comp = payload[10];
      uint8_t filt = payload[11];
      sink->interlace = payload[12];
      if (sink->width == 0 || sink->height == 0 || sink->width > 65536u || sink->height > 65536u ||
          comp != 0 || filt != 0 || sink->interlace > 1) {
        status = FP_ERR_UNSUPPORTED_FMT;
        goto cleanup;
      }
      int ch = png_channels(sink->color_type);
      if (ch == 0) { status = FP_ERR_UNSUPPORTED_FMT; goto cleanup; }
      int bd = sink->bit_depth;
      if (bd != 1 && bd != 2 && bd != 4 && bd != 8 && bd != 16) {
        status = FP_ERR_UNSUPPORTED_FMT;
        goto cleanup;
      }
      if ((sink->color_type == 2 || sink->color_type == 4 || sink->color_type == 6) && bd < 8) {
        status = FP_ERR_CORRUPT_DATA;
        goto cleanup;
      }
      if (sink->color_type == 3 && bd == 16) {
        status = FP_ERR_CORRUPT_DATA;
        goto cleanup;
      }
      ihdr_seen = 1;
    } else if (memcmp(type, "PLTE", 4) == 0) {
      if (clen % 3 != 0 || clen > 768) { status = FP_ERR_CORRUPT_DATA; goto cleanup; }
      memcpy(sink->plte, payload, clen);
      sink->plte_count = (int)(clen / 3u);
    } else if (memcmp(type, "tRNS", 4) == 0) {
      sink->has_trns = 1;
      if (sink->color_type == 3) {
        uint32_t n = clen > 256u ? 256u : clen;
        memcpy(sink->trns_alpha, payload, n);
      } else if (sink->color_type == 0 && clen >= 2) {
        sink->trns_r = (uint16_t)((payload[0] << 8) | payload[1]);
      } else if (sink->color_type == 2 && clen >= 6) {
        sink->trns_r = (uint16_t)((payload[0] << 8) | payload[1]);
        sink->trns_g = (uint16_t)((payload[2] << 8) | payload[3]);
        sink->trns_b = (uint16_t)((payload[4] << 8) | payload[5]);
      }
    } else if (memcmp(type, "IDAT", 4) == 0) {
      first_idat = p;
      break;
    } else if (memcmp(type, "IEND", 4) == 0) {
      break;
    }
    p = after;
  }

  if (!ihdr_seen || !first_idat) {
    status = FP_ERR_CORRUPT_DATA;
    goto cleanup;
  }
  if (sink->color_type == 3 && sink->plte_count == 0) {
    status = FP_ERR_CORRUPT_DATA;
    goto cleanup;
  }

  int ch = png_channels(sink->color_type);
  size_t max_row_bytes = (size_t)(((uint64_t)sink->width * (uint64_t)ch * (uint64_t)sink->bit_depth + 7ULL) >> 3);
  if (max_row_bytes == 0 || max_row_bytes > (1u << 24)) {
    status = FP_ERR_CORRUPT_DATA;
    goto cleanup;
  }
  sink->row_cap = max_row_bytes;
  sink->prev_row = (uint8_t*)calloc(1, max_row_bytes);
  sink->cur_row = (uint8_t*)calloc(1, max_row_bytes);
  if (!sink->prev_row || !sink->cur_row) {
    status = FP_ERR_ALLOC;
    goto cleanup;
  }

  /* Sampling limits histogram work. Indexed images need only a counter
   * update per pixel, so retain their palette populations up to 16 MP. */
  uint64_t total_px = (uint64_t)sink->width * (uint64_t)sink->height;
  /* At stride 4, 256 MP already gives 16M samples. Keep 8-bit channel
   * sums within uint32_t even if every sample falls in a single bin. */
  if (total_px > 16ULL * 16000000ULL || (flags & (FP_FLAG_FORCE_FULL_DECODE | FP_FLAG_DENSE_PNG)) ||
      total_px <= 262144ULL || sink->interlace != 0 || sink->color_type == 3) {
    sink->sample_stride = (total_px > 16000000ULL) ? (uint32_t)(1ULL + total_px / 16000000ULL) : 1u;
  } else if (total_px <= 2200000ULL) {
    sink->sample_stride = 2u;
  } else {
    sink->sample_stride = 4u;
  }

  sink->pass = 0;
  png_setup_pass(sink);

  inf->png_end = end;
  inf->next_chunk = first_idat;
  inf->chunk_ptr = NULL;
  inf->chunk_end = NULL;

  status = inf_run(inf, sink);
  if (status != FP_OK) goto cleanup;

  if (sink->color_type == 3) {
    int ignore_alpha = (flags & FP_FLAG_IGNORE_TRANSPARENT) ? 1 : 0;
    for (int i = 0; i < sink->plte_count; ++i) {
      uint32_t cnt = sink->plte_counts[i];
      if (cnt == 0u) continue;
      if (ignore_alpha && sink->trns_alpha[i] < 128u) continue;
      if (l1) {
        fp_l1_add_rgb_w(l1, sink->plte[i * 3], sink->plte[i * 3 + 1], sink->plte[i * 3 + 2], cnt);
      } else {
        fp_hist_add_rgb_w(hist, sink->plte[i * 3], sink->plte[i * 3 + 1], sink->plte[i * 3 + 2], cnt);
      }
    }
  }

  if (info) {
    info->width = sink->width;
    info->height = sink->height;
    info->sampled_pixels = l1 ? l1->total_pixels : hist->total_pixels;
    info->format = (sink->color_type == 3) ? FP_FMT_PNG_INDEXED : FP_FMT_PNG;
  }

cleanup:
  if (sink) {
    free(sink->prev_row);
    free(sink->cur_row);
    free(sink);
  }
  free(inf);
  return status;
}

int32_t fp_decode_png_to_hist(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpHist* hist,
    FpImageInfo* info) {
  return fp_decode_png_common(data, len, flags, hist, NULL, info);
}

int32_t fp_decode_png_to_l1(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpL1Hist* l1,
    FpImageInfo* info) {
  return fp_decode_png_common(data, len, flags, NULL, l1, info);
}
