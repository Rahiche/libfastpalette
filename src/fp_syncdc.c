#if !defined(_WIN32) && !defined(__APPLE__) && !defined(_POSIX_C_SOURCE)
#  define _POSIX_C_SOURCE 200112L
#endif

#include "fp_internal.h"

#include <stdlib.h>

#if defined(_WIN32) || defined(FP_NO_PTHREADS)

int fp_syncdc_last_diag(FpSyncDcDiag* out) {
  if (!out) return 0;
  memset(out, 0, sizeof(*out));
  out->reject_code = 7;
  return 1;
}

FP_EXPORT void fp_jpeg_pool_shutdown(void) {}

int32_t fp_decode_jpeg_syncdc_to_hist(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpHist* hist,
    FpImageInfo* info) {
  (void)data; (void)len; (void)flags; (void)hist; (void)info;
  return FP_ERR_UNSUPPORTED_FMT;
}

int32_t fp_decode_jpeg_syncdc_to_l1(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpL1Hist* l1,
    FpImageInfo* info) {
  (void)data; (void)len; (void)flags; (void)l1; (void)info;
  return FP_ERR_UNSUPPORTED_FMT;
}

#else

#include <pthread.h>
#include <sched.h>
#include <unistd.h>

/*
 * SyncDC-JPEG: Bit-Exact Parallel Decoding of Non-Restart (DRI=0) Baseline JPEGs
 *
 * Uses circular autocorrelation contrast over the periodic MCU component mask
 * ([Y,Y,Y,Y,C,C] for 4:2:0, [Y,Y,C,C] for 4:2:2, [Y,C,C] for 4:4:4) with 512 B
 * prefix burn-in, canonical bitstream checkpointing (multi-0xFF safe), seamless
 * continuation fallback, and an idle-safe pthread_cond_wait pool (0% idle CPU).
 */

#define SYNCDC_FAST_BITS  10
#define SYNCDC_FAST_SIZE  (1 << SYNCDC_FAST_BITS)
#define SYNCDC_SKIP2_BITS 12
#define SYNCDC_SKIP2_SIZE (1 << SYNCDC_SKIP2_BITS)
#define SYNCDC_THREADS    4
#define SYNCDC_MAX_CK     16
#define SYNCDC_BURN_B     512
#define SYNCDC_MIN_SCAN_B 40000u

typedef struct {
  const uint8_t* ptr;
  const uint8_t* end;
  uint64_t       buf;
  int            nbits;
  int            hit_marker;
  uint8_t        marker;
} SdcBits;

typedef struct {
  int32_t  mincode[17];
  int32_t  maxcode[17];
  int32_t  valptr[17];
  uint8_t  values[256];
  uint16_t fast[SYNCDC_FAST_SIZE];
  uint16_t skip2[SYNCDC_SKIP2_SIZE];
  uint8_t  valid;
} SdcHuff;

typedef struct {
  uint8_t id;
  int     h_samp;
  int     v_samp;
  int     q_id;
  int     dc_id;
  int     ac_id;
} SdcComp;

typedef struct {
  uint32_t width;
  uint32_t height;
  int      num_comps;
  int      max_h;
  int      max_v;
  int      mcu_w;
  int      mcu_h;
  int      restart_interval;
  int      adobe_transform;
  uint16_t qtables[4][64];
  uint8_t  qvalid[4];
  SdcComp  comps[4];
  SdcHuff  dc_huff[4];
  SdcHuff  ac_huff[4];
} SdcDec;

typedef struct {
  uint8_t comp_idx[16];
  int     nb;
} SdcMcuMap;

typedef struct {
  const uint8_t* ptr;
  uint8_t        rem_bits;
  uint8_t        blk;
} SdcCheckpoint;

static inline uint8_t sdc_clamp_u8(int v) {
  return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
}

static inline uint64_t sdc_load_be64(const uint8_t* p) {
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

static inline void sdc_bits_init(SdcBits* b, const uint8_t* ptr, const uint8_t* end) {
  b->ptr = ptr;
  b->end = end;
  b->buf = 0;
  b->nbits = 0;
  b->hit_marker = 0;
  b->marker = 0;
}

static void sdc_bits_refill_slow(SdcBits* b) {
  while (b->nbits <= 56) {
    if (b->hit_marker || b->ptr >= b->end) {
      b->nbits = 64;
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
        b->buf |= (uint64_t)0xFFu << (56 - b->nbits);
        b->nbits += 8;
        continue;
      }
      while (next == 0xFFu && b->ptr < b->end) {
        next = *b->ptr++;
      }
      if (next == 0x00u) {
        b->buf |= (uint64_t)0xFFu << (56 - b->nbits);
        b->nbits += 8;
        continue;
      }
      b->hit_marker = 1;
      b->marker = next;
      b->nbits = 64;
      return;
    }
    b->buf |= (uint64_t)byte << (56 - b->nbits);
    b->nbits += 8;
  }
}

static inline void sdc_bits_refill(SdcBits* b) {
  if (!b->hit_marker && b->ptr + 8 <= b->end) {
    uint64_t w = sdc_load_be64(b->ptr);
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
  sdc_bits_refill_slow(b);
}

static inline int sdc_bits_get(SdcBits* b, int n) {
  if (n == 0) return 0;
  if (b->nbits < n) sdc_bits_refill(b);
  int val = (int)(b->buf >> (64 - n));
  b->buf <<= n;
  b->nbits -= n;
  return val;
}

static inline void sdc_bits_skip(SdcBits* b, int n) {
  if (n == 0) return;
  if (b->nbits < n) sdc_bits_refill(b);
  b->buf <<= n;
  b->nbits -= n;
}

static inline int sdc_receive_extend(SdcBits* b, int s) {
  if (s == 0) return 0;
  int v = sdc_bits_get(b, s);
  int m = 1 << (s - 1);
  if (v < m) v -= (1 << s) - 1;
  return v;
}

static void sdc_huff_build(SdcHuff* h, const uint8_t bits[17], const uint8_t* vals, int total) {
  memset(h, 0, sizeof(*h));
  if (total > 256) total = 256;
  memcpy(h->values, vals, (size_t)total);

  int code = 0;
  int idx = 0;
  for (int len = 1; len <= 16; ++len) {
    int count = bits[len];
    if (count == 0) {
      h->mincode[len] = 0;
      h->maxcode[len] = -1;
      h->valptr[len] = 0;
    } else {
      h->mincode[len] = code;
      h->valptr[len] = idx;
      for (int i = 0; i < count && idx < total; ++i, ++idx, ++code) {
        if (len <= SYNCDC_FAST_BITS) {
          int shift = SYNCDC_FAST_BITS - len;
          int base = code << shift;
          int span = 1 << shift;
          uint16_t entry = (uint16_t)(((uint16_t)len << 8) | h->values[idx]);
          for (int j = 0; j < span; ++j) h->fast[base + j] = entry;
        }
      }
      h->maxcode[len] = code - 1;
    }
    code <<= 1;
  }

  for (uint32_t pat = 0; pat < SYNCDC_SKIP2_SIZE; ++pat) {
    uint32_t cur = pat;
    int rem = SYNCDC_SKIP2_BITS;
    int total_c = 0;
    int total_k = 0;
    while (rem >= 1) {
      uint32_t idx10 = (cur >> (SYNCDC_SKIP2_BITS - SYNCDC_FAST_BITS)) & (SYNCDC_FAST_SIZE - 1u);
      uint16_t e = h->fast[idx10];
      if (e == 0u) break;
      int clen = e >> 8;
      int rs = e & 0xFF;
      if (clen > rem) break;
      if (rs == 0x00) {
        total_c += clen;
        total_k = 64;
        break;
      }
      int sz = rs & 0x0F;
      int step = clen + sz;
      if (step > rem) break;
      total_c += step;
      total_k += (rs >> 4) + 1;
      cur = (cur << step) & (SYNCDC_SKIP2_SIZE - 1u);
      rem -= step;
      if (total_k >= 64) {
        total_k = 64;
        break;
      }
    }
    if (total_c > 0 && total_c <= SYNCDC_SKIP2_BITS) {
      h->skip2[pat] = (uint16_t)((total_c << 7) | (total_k > 64 ? 64 : total_k));
    }
  }
  h->valid = 1;
}

static inline int sdc_huff_decode(SdcBits* b, const SdcHuff* h) {
  if (b->nbits < 16) sdc_bits_refill(b);
  uint32_t idx = (uint32_t)(b->buf >> (64 - SYNCDC_FAST_BITS));
  uint16_t entry = h->fast[idx];
  if (entry != 0u) {
    int len = entry >> 8;
    b->buf <<= len;
    b->nbits -= len;
    return entry & 0xFF;
  }
  int code = 0;
  for (int len = 1; len <= 16; ++len) {
    code = (code << 1) | sdc_bits_get(b, 1);
    if (h->maxcode[len] >= 0 && code <= h->maxcode[len]) {
      return h->values[h->valptr[len] + (code - h->mincode[len])];
    }
  }
  return -1;
}

static inline int sdc_skip_ac(SdcBits* b, const SdcHuff* ah) {
  int k = 1;
  while (k < 64) {
    if (b->nbits < 16) sdc_bits_refill(b);
    if (k <= 47) {
      uint16_t e = ah->skip2[(uint32_t)(b->buf >> (64 - SYNCDC_SKIP2_BITS))];
      if (e != 0u) {
        int c = e >> 7;
        int ka = e & 127;
        b->buf <<= c;
        b->nbits -= c;
        if (ka >= 64) return 1;
        k += ka;
        continue;
      }
    }
    int rs = sdc_huff_decode(b, ah);
    if (rs < 0) return 0;
    if (rs == 0x00) return 1;
    k += (rs >> 4);
    if (k >= 64) return 0;
    int sz = rs & 0x0F;
    if (sz > 0) sdc_bits_skip(b, sz);
    k++;
  }
  return 1;
}

static inline int sdc_dec_fast(SdcBits* b, const SdcHuff* dh, const SdcHuff* ah, int16_t* df) {
  int s = sdc_huff_decode(b, dh);
  if (s < 0 || s > 15) return 0;
  *df = (int16_t)sdc_receive_extend(b, s);
  return sdc_skip_ac(b, ah);
}

static inline int sdc_dec_score(
    SdcBits* b, const SdcHuff* dh, const SdcHuff* ah,
    int16_t* df, int* ab, int* asy) {
  int s = sdc_huff_decode(b, dh);
  if (s < 0 || s > 15) return 0;
  *df = (int16_t)sdc_receive_extend(b, s);
  int k = 1, bt = 0, sy = 0;
  while (k < 64) {
    if (b->nbits < 16) sdc_bits_refill(b);
    int rs = sdc_huff_decode(b, ah);
    if (rs < 0) return 0;
    sy++;
    if (rs == 0) { *ab = bt; *asy = sy; return 1; }
    k += (rs >> 4);
    if (k >= 64) return 0;
    int sz = rs & 15;
    if (sz > 0) { sdc_bits_skip(b, sz); bt += sz; }
    k++;
  }
  *ab = bt; *asy = sy;
  return 1;
}

static const uint8_t* sdc_skip_scan_to_marker(const uint8_t* p, const uint8_t* end) {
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

static inline const uint8_t* sdc_prev_data_byte(const uint8_t* p, const uint8_t* ss) {
  if (p <= ss) return ss;
  p--;
  if (p > ss && p[0] == 0x00u && p[-1] == 0xFFu) {
    p--;
    while (p > ss && p[-1] == 0xFFu) p--;
  }
  return p;
}

static inline SdcCheckpoint sdc_canon(const SdcBits* b, const uint8_t* ss, uint8_t blk) {
  const uint8_t* p = b->ptr;
  int fb = b->nbits >> 3;
  int bi = b->nbits & 7;
  while (fb > 0 && p > ss) {
    p = sdc_prev_data_byte(p, ss);
    fb--;
  }
  SdcCheckpoint ck = { p, (uint8_t)bi, blk };
  return ck;
}

static inline int sdc_ck_eq(SdcCheckpoint a, SdcCheckpoint b) {
  return a.ptr == b.ptr && a.rem_bits == b.rem_bits && a.blk == b.blk;
}

static inline const uint8_t* sdc_safe_cut(const uint8_t* p, const uint8_t* e) {
  if (p >= e) return e;
  if (*p == 0xFFu) p++;
  if (p < e && *p == 0x00u && p[-1] == 0xFFu) p++;
  return p;
}

static int sdc_pick_phase(
    const SdcDec* d, const SdcMcuMap* mm,
    const uint8_t* start, const uint8_t* end, int pb) {
  int best_ph = 0;
  double best_sc = -1e18;
  for (int ph = 0; ph < mm->nb; ++ph) {
    SdcBits b;
    sdc_bits_init(&b, start, end);
    int blk = ph, ok = 1, blks = 0;
    double yab = 0, cab = 0, ey = 0, ec = 0, yn = 0, cn = 0, dca = 0;
    while (b.ptr < start + pb && b.ptr < end && !b.hit_marker) {
      int c = mm->comp_idx[blk];
      int16_t df = 0;
      int ab = 0, asy = 0;
      if (!sdc_dec_score(&b, &d->dc_huff[d->comps[c].dc_id], &d->ac_huff[d->comps[c].ac_id],
                         &df, &ab, &asy) ||
          abs((int)df) > 2047) {
        ok = 0;
        break;
      }
      if (c == 0) { yab += ab; ey += asy; yn += 1.0; }
      else        { cab += ab; ec += asy; cn += 1.0; }
      dca += (double)abs((int)df);
      blk = (blk + 1) % mm->nb;
      blks++;
    }
    if (ok && blks > 0) {
      double sc = (yn > 0.0 && cn > 0.0)
          ? (1.5 * (yab / yn - cab / cn) + 0.8 * (ey / yn - ec / cn) - 0.12 * (dca / blks))
          : -(dca / blks);
      if (sc > best_sc) { best_sc = sc; best_ph = ph; }
    }
  }
  return best_ph;
}

typedef struct {
  const SdcDec*    dec;
  const SdcMcuMap* mm;
  const uint8_t*   ss;
  const uint8_t*   se;
  const uint8_t*   start;
  const uint8_t*   stop;
  int              tid;
  int              T;
  int              cap;
  int              cnt;
  int              phase;
  int              matched_next_ci;
  int16_t*         dc;
  int              dc_alloc;
  int16_t          end_pred[4];
  int              end_blk;
  SdcBits          end_bits;
  SdcCheckpoint    head_ck[SYNCDC_MAX_CK];
  int              head_idx[SYNCDC_MAX_CK];
  int              n_head;
} SdcSlice;

typedef struct {
  int             initialized;
  int             quit;
  int             job_gen;
  pthread_mutex_t api_mu;
  pthread_mutex_t mu;
  pthread_cond_t  cv;
  int             bar_cnt;
  int             bar_gen;
  int             done_cnt;
  int             want_l1;
  int             emit_ok;
  int             emit_use_rgb;
  int             emit_q0[3];
  const SdcDec*   emit_dec;
  SdcMcuMap       emit_mm;
  int16_t*        dc_out;
  int             dc_out_alloc;
  FpL1Bin*        l1_bins[SYNCDC_THREADS];
  uint32_t        l1_total[SYNCDC_THREADS];
  uint32_t        l1_chroma[SYNCDC_THREADS];
  uint32_t        l1_gray[SYNCDC_THREADS][256];
  SdcSlice        sl[SYNCDC_THREADS];
  pthread_t       th[SYNCDC_THREADS];
} SdcPool;

static SdcPool g_sdc_pool = {
  .initialized = 0,
  .quit = 0,
  .job_gen = 0,
  .api_mu = PTHREAD_MUTEX_INITIALIZER,
  .mu = PTHREAD_MUTEX_INITIALIZER,
  .cv = PTHREAD_COND_INITIALIZER,
};

static FpSyncDcDiag g_sdc_last_diag;

int fp_syncdc_last_diag(FpSyncDcDiag* out) {
  if (!out) return 0;
  pthread_mutex_lock(&g_sdc_pool.api_mu);
  *out = g_sdc_last_diag;
  pthread_mutex_unlock(&g_sdc_pool.api_mu);
  return 1;
}

static inline void sdc_cpu_pause(void) {
#if defined(__aarch64__) || defined(__arm64__)
  __asm__ volatile("yield" ::: "memory");
#elif defined(__x86_64__)
  __asm__ volatile("pause" ::: "memory");
#endif
}

static inline void sdc_spin_wait(uint32_t* spins) {
  if (++(*spins) < 1024u) {
    sdc_cpu_pause();
  } else {
    sched_yield();
  }
}

static int sdc_online_cpus(void) {
  static int cached = 0;
  int v = __atomic_load_n(&cached, __ATOMIC_RELAXED);
  if (v > 0) return v;
#ifdef _SC_NPROCESSORS_ONLN
  long n = sysconf(_SC_NPROCESSORS_ONLN);
  v = (n > 0) ? (int)n : SYNCDC_THREADS;
#else
  v = SYNCDC_THREADS;
#endif
  __atomic_store_n(&cached, v, __ATOMIC_RELAXED);
  return v;
}

static void sdc_pool_barrier(SdcPool* p) {
  int g = __atomic_load_n(&p->bar_gen, __ATOMIC_ACQUIRE);
  if (__atomic_add_fetch(&p->bar_cnt, 1, __ATOMIC_ACQ_REL) == SYNCDC_THREADS) {
    __atomic_store_n(&p->bar_cnt, 0, __ATOMIC_RELEASE);
    __atomic_add_fetch(&p->bar_gen, 1, __ATOMIC_ACQ_REL);
  } else {
    uint32_t spins = 0u;
    while (__atomic_load_n(&p->bar_gen, __ATOMIC_ACQUIRE) == g) sdc_spin_wait(&spins);
  }
}

static void sdc_run_slice(SdcPool* p, int tid) {
  SdcSlice* w = &p->sl[tid];
  const SdcDec* d = w->dec;
  const SdcMcuMap* mm = w->mm;
  int is_last = (tid + 1 == w->T);

  w->phase = (tid == 0) ? 0 : sdc_pick_phase(d, mm, w->start, w->se, SYNCDC_BURN_B);
  SdcBits b;
  sdc_bits_init(&b, w->start, w->se);
  int blk = w->phase;
  int16_t pred[4] = {0, 0, 0, 0};
  int oi = 0;
  w->n_head = 0;

  if (tid > 0) {
    while (b.ptr < w->start + SYNCDC_BURN_B && !b.hit_marker && b.ptr < b.end && oi < w->cap) {
      int c = mm->comp_idx[blk];
      int16_t df = 0;
      if (!sdc_dec_fast(&b, &d->dc_huff[d->comps[c].dc_id], &d->ac_huff[d->comps[c].ac_id], &df)) break;
      pred[c] = (int16_t)(pred[c] + df);
      w->dc[oi++] = pred[c];
      blk = (blk + 1) % mm->nb;
    }
    for (int i = 0; i < SYNCDC_MAX_CK && !b.hit_marker && b.ptr < b.end && oi < w->cap; ++i) {
      w->head_ck[w->n_head] = sdc_canon(&b, w->ss, (uint8_t)blk);
      w->head_idx[w->n_head] = oi;
      w->n_head++;
      int c = mm->comp_idx[blk];
      int16_t df = 0;
      if (!sdc_dec_fast(&b, &d->dc_huff[d->comps[c].dc_id], &d->ac_huff[d->comps[c].ac_id], &df)) break;
      pred[c] = (int16_t)(pred[c] + df);
      w->dc[oi++] = pred[c];
      blk = (blk + 1) % mm->nb;
    }
  }

  sdc_pool_barrier(p);

  SdcSlice* nxt = is_last ? NULL : &p->sl[tid + 1];
  const uint8_t* check_at = is_last ? w->se : (w->stop + SYNCDC_BURN_B - 16);
  const uint8_t* hard_stop = is_last ? w->se
      : ((w->stop + SYNCDC_BURN_B + 1536 < w->se) ? (w->stop + SYNCDC_BURN_B + 1536) : w->se);
  w->matched_next_ci = -1;
  int post_m = 0;

  while (oi < w->cap && (is_last || (!b.hit_marker && b.ptr < hard_stop))) {
    int c = mm->comp_idx[blk];
    int16_t df = 0;
    if (!sdc_dec_fast(&b, &d->dc_huff[d->comps[c].dc_id], &d->ac_huff[d->comps[c].ac_id], &df)) break;
    pred[c] = (int16_t)(pred[c] + df);
    w->dc[oi++] = pred[c];
    blk = (blk + 1) % mm->nb;
    if ((b.hit_marker || b.ptr >= b.end) && ++post_m >= 32) break;
    if (!is_last && !b.hit_marker && b.ptr >= check_at && nxt->n_head > 0) {
      SdcCheckpoint cur = sdc_canon(&b, w->ss, (uint8_t)blk);
      for (int ci = 0; ci < nxt->n_head; ++ci) {
        if (sdc_ck_eq(cur, nxt->head_ck[ci])) {
          w->matched_next_ci = ci;
          goto done_slice;
        }
      }
    }
  }

done_slice:
  w->cnt = oi;
  w->end_blk = blk;
  w->end_bits = b;
  memcpy(w->end_pred, pred, sizeof(pred));
}

static inline void sdc_l1_add_local(
    FpL1Bin* bins, uint8_t r, uint8_t g, uint8_t b,
    uint32_t* total, uint32_t* chroma_diff, uint32_t gray[256]) {
  uint32_t idx = (((uint32_t)r >> 4) << 8) | (((uint32_t)g >> 4) << 4) | ((uint32_t)b >> 4);
#if defined(FP_INTERNAL_NEON)
  uint32x4_t cur = vld1q_u32(&bins[idx].w);
  uint32x4_t add = {1u, (uint32_t)r, (uint32_t)g, (uint32_t)b};
  vst1q_u32(&bins[idx].w, vaddq_u32(cur, add));
#else
  bins[idx].w += 1u;
  bins[idx].r += (uint32_t)r;
  bins[idx].g += (uint32_t)g;
  bins[idx].b += (uint32_t)b;
#endif
  (*total)++;
  *chroma_diff |= (uint32_t)((r ^ g) | (g ^ b));
  if (*chroma_diff == 0u) gray[r]++;
}

static void sdc_emit_l1_chunk(SdcPool* p, int tid) {
  const SdcDec* dec = p->emit_dec;
  const SdcMcuMap* mm = &p->emit_mm;
  FpL1Bin* bins = p->l1_bins[tid];
  memset(bins, 0, 4096u * sizeof(FpL1Bin));
  memset(p->l1_gray[tid], 0, 256u * sizeof(uint32_t));
  uint32_t total = 0u, chroma_diff = 0u;
  uint32_t* gray = p->l1_gray[tid];

  int my0 = (dec->mcu_h * tid) / SYNCDC_THREADS;
  int my1 = (dec->mcu_h * (tid + 1)) / SYNCDC_THREADS;
  int q0 = p->emit_q0[0], q1 = p->emit_q0[1], q2 = p->emit_q0[2];
  int use_rgb = p->emit_use_rgb;
  const int16_t* dc_out = p->dc_out;

  /* Specialized ultra-fast 4:2:0 YCbCr path (zero inner divisions, chroma computed once/MCU) */
  if (!use_rgb && mm->nb == 6 && dec->max_h == 2 && dec->max_v == 2 &&
      dec->comps[0].h_samp == 2 && dec->comps[0].v_samp == 2 &&
      dec->comps[1].h_samp == 1 && dec->comps[1].v_samp == 1 &&
      dec->comps[2].h_samp == 1 && dec->comps[2].v_samp == 1) {
    int bi = my0 * dec->mcu_w * 6;
    for (int my = my0; my < my1; ++my) {
      int base_py = my * 16;
      int row1_ok = ((uint32_t)(base_py + 8) < dec->height);
      for (int mx = 0; mx < dec->mcu_w; ++mx) {
        int base_px = mx * 16;
        int y0 = ((dc_out[bi + 0] * q0 + 4) >> 3) + 128;
        int y1 = ((dc_out[bi + 1] * q0 + 4) >> 3) + 128;
        int y2 = ((dc_out[bi + 2] * q0 + 4) >> 3) + 128;
        int y3 = ((dc_out[bi + 3] * q0 + 4) >> 3) + 128;
        int cb = sdc_clamp_u8(((dc_out[bi + 4] * q1 + 4) >> 3) + 128) - 128;
        int cr = sdc_clamp_u8(((dc_out[bi + 5] * q2 + 4) >> 3) + 128) - 128;
        bi += 6;

        int dr = (91881 * cr + 32768) >> 16;
        int dg = (22554 * cb + 46802 * cr + 32768) >> 16;
        int db = (116130 * cb + 32768) >> 16;

        int col1_ok = ((uint32_t)(base_px + 8) < dec->width);
        int yv0 = sdc_clamp_u8(y0);
        sdc_l1_add_local(bins, sdc_clamp_u8(yv0 + dr), sdc_clamp_u8(yv0 - dg), sdc_clamp_u8(yv0 + db),
                         &total, &chroma_diff, gray);
        if (col1_ok) {
          int yv1 = sdc_clamp_u8(y1);
          sdc_l1_add_local(bins, sdc_clamp_u8(yv1 + dr), sdc_clamp_u8(yv1 - dg), sdc_clamp_u8(yv1 + db),
                           &total, &chroma_diff, gray);
        }
        if (row1_ok) {
          int yv2 = sdc_clamp_u8(y2);
          sdc_l1_add_local(bins, sdc_clamp_u8(yv2 + dr), sdc_clamp_u8(yv2 - dg), sdc_clamp_u8(yv2 + db),
                           &total, &chroma_diff, gray);
          if (col1_ok) {
            int yv3 = sdc_clamp_u8(y3);
            sdc_l1_add_local(bins, sdc_clamp_u8(yv3 + dr), sdc_clamp_u8(yv3 - dg), sdc_clamp_u8(yv3 + db),
                             &total, &chroma_diff, gray);
          }
        }
      }
    }
  } else {
    int bi = my0 * dec->mcu_w * mm->nb;
    for (int my = my0; my < my1; ++my) {
      int base_py = my * dec->max_v * 8;
      for (int mx = 0; mx < dec->mcu_w; ++mx) {
        int base_px = mx * dec->max_h * 8;
        uint8_t cv[3][16];
        int cc[3] = {0, 0, 0};
        for (int j = 0; j < mm->nb; ++j) {
          int c = mm->comp_idx[j];
          cv[c][cc[c]++] = sdc_clamp_u8(((dc_out[bi++] * p->emit_q0[c] + 4) >> 3) + 128);
        }
        for (int vy = 0; vy < dec->max_v; ++vy) {
          if ((uint32_t)(base_py + vy * 8) >= dec->height) continue;
          for (int hx = 0; hx < dec->max_h; ++hx) {
            if ((uint32_t)(base_px + hx * 8) >= dec->width) continue;
            int yv = cv[0][vy * dec->max_h + hx];
            int u  = cv[1][(vy * dec->comps[1].v_samp / dec->max_v) * dec->comps[1].h_samp +
                           (hx * dec->comps[1].h_samp / dec->max_h)];
            int v  = cv[2][(vy * dec->comps[2].v_samp / dec->max_v) * dec->comps[2].h_samp +
                           (hx * dec->comps[2].h_samp / dec->max_h)];
            uint8_t r8, g8, b8;
            if (use_rgb) {
              r8 = (uint8_t)yv; g8 = (uint8_t)u; b8 = (uint8_t)v;
            } else {
              int cb = u - 128, cr = v - 128;
              r8 = sdc_clamp_u8(yv + ((91881 * cr + 32768) >> 16));
              g8 = sdc_clamp_u8(yv - ((22554 * cb + 46802 * cr + 32768) >> 16));
              b8 = sdc_clamp_u8(yv + ((116130 * cb + 32768) >> 16));
            }
            sdc_l1_add_local(bins, r8, g8, b8, &total, &chroma_diff, gray);
          }
        }
      }
    }
  }
  p->l1_total[tid] = total;
  p->l1_chroma[tid] = chroma_diff;
}

typedef struct { SdcPool* p; int tid; } SdcWorkerArg;

static void* sdc_worker_loop(void* arg) {
  SdcWorkerArg* wa = (SdcWorkerArg*)arg;
  SdcPool* p = wa->p;
  int tid = wa->tid;
  free(wa);
  int my_gen = 0;
  for (;;) {
    pthread_mutex_lock(&p->mu);
    while (!p->quit && p->job_gen == my_gen) {
      pthread_cond_wait(&p->cv, &p->mu);
    }
    int q = p->quit;
    my_gen = p->job_gen;
    pthread_mutex_unlock(&p->mu);
    if (q) return NULL;
    sdc_run_slice(p, tid);
    __atomic_add_fetch(&p->done_cnt, 1, __ATOMIC_ACQ_REL);
    if (p->want_l1) {
      sdc_pool_barrier(p);
      if (p->emit_ok) {
        sdc_emit_l1_chunk(p, tid);
      }
      __atomic_add_fetch(&p->done_cnt, 1, __ATOMIC_ACQ_REL);
    }
  }
}

static int sdc_pool_ensure(SdcPool* p, int cap, int total_blks) {
  if (!p->initialized) {
    p->quit = 0;
    p->job_gen = 0;
    p->bar_cnt = 0;
    p->bar_gen = 0;
    p->done_cnt = 0;
    p->dc_out = NULL;
    p->dc_out_alloc = 0;
    for (int k = 0; k < SYNCDC_THREADS; ++k) {
      memset(&p->sl[k], 0, sizeof(SdcSlice));
      p->l1_bins[k] = (FpL1Bin*)malloc(4096u * sizeof(FpL1Bin));
      if (!p->l1_bins[k]) return 0;
    }
    for (int k = 1; k < SYNCDC_THREADS; ++k) {
      SdcWorkerArg* wa = (SdcWorkerArg*)malloc(sizeof(SdcWorkerArg));
      if (!wa) return 0;
      wa->p = p;
      wa->tid = k;
      if (pthread_create(&p->th[k], NULL, sdc_worker_loop, wa) != 0) {
        free(wa);
        return 0;
      }
    }
    p->initialized = 1;
  }
  if (p->dc_out_alloc < total_blks) {
    int16_t* nb = (int16_t*)realloc(p->dc_out, (size_t)total_blks * sizeof(int16_t));
    if (!nb) return 0;
    p->dc_out = nb;
    p->dc_out_alloc = total_blks;
  }
  for (int k = 0; k < SYNCDC_THREADS; ++k) {
    if (p->sl[k].dc_alloc < cap) {
      int16_t* nb = (int16_t*)realloc(p->sl[k].dc, (size_t)cap * sizeof(int16_t));
      if (!nb) return 0;
      p->sl[k].dc = nb;
      p->sl[k].dc_alloc = cap;
    }
  }
  return 1;
}

FP_EXPORT void fp_jpeg_pool_shutdown(void) {
  pthread_mutex_lock(&g_sdc_pool.api_mu);
  if (g_sdc_pool.initialized) {
    pthread_mutex_lock(&g_sdc_pool.mu);
    g_sdc_pool.quit = 1;
    pthread_cond_broadcast(&g_sdc_pool.cv);
    pthread_mutex_unlock(&g_sdc_pool.mu);
    for (int k = 1; k < SYNCDC_THREADS; ++k) {
      pthread_join(g_sdc_pool.th[k], NULL);
    }
    for (int k = 0; k < SYNCDC_THREADS; ++k) {
      free(g_sdc_pool.sl[k].dc);
      g_sdc_pool.sl[k].dc = NULL;
      g_sdc_pool.sl[k].dc_alloc = 0;
      free(g_sdc_pool.l1_bins[k]);
      g_sdc_pool.l1_bins[k] = NULL;
    }
    free(g_sdc_pool.dc_out);
    g_sdc_pool.dc_out = NULL;
    g_sdc_pool.dc_out_alloc = 0;
    g_sdc_pool.initialized = 0;
  }
  pthread_mutex_unlock(&g_sdc_pool.api_mu);
}

static const uint8_t* sdc_parse_header(
    const uint8_t* data, size_t len, SdcDec* d, const uint8_t** out_se, int* out_rgb_ids, int* out_reject) {
  memset(d, 0, sizeof(*d));
  d->adobe_transform = -1;
  *out_rgb_ids = 0;
  if (out_reject) *out_reject = 1;
  if (len < 4 || data[0] != 0xFFu || data[1] != 0xD8u) return NULL;
  const uint8_t* p = data + 2;
  const uint8_t* end = data + len;
  int sof_seen = 0;

  while (p < end) {
    if (*p != 0xFFu) return NULL;
    while (p < end && *p == 0xFFu) p++;
    if (p >= end) return NULL;
    uint8_t m = *p++;
    if (m == 0xD9u) return NULL;
    if (m == 0x01u || (m >= 0xD0u && m <= 0xD7u)) continue;
    if (p + 2 > end) return NULL;
    uint32_t seg = ((uint32_t)p[0] << 8) | p[1];
    if (seg < 2 || p + seg > end) return NULL;
    const uint8_t* sp = p + 2;
    size_t sl = seg - 2;
    p += seg;

    if (m == 0xDDu && sl >= 2) {
      d->restart_interval = (int)(((uint32_t)sp[0] << 8) | sp[1]);
    } else if (m == 0xEEu && sl >= 12 &&
               sp[0] == 'A' && sp[1] == 'd' && sp[2] == 'o' && sp[3] == 'b' && sp[4] == 'e') {
      d->adobe_transform = (int)sp[11];
    } else if (m == 0xDBu) {
      size_t o = 0;
      while (o + 65 <= sl) {
        uint8_t info = sp[o++];
        int prec = info >> 4, t = info & 15;
        if (prec != 0 || t > 3) return NULL;
        for (int i = 0; i < 64; ++i) d->qtables[t][i] = sp[o + i];
        d->qvalid[t] = 1;
        o += 64;
      }
    } else if (m == 0xC4u) {
      size_t o = 0;
      while (o + 17 <= sl) {
        uint8_t t = sp[o++], bits[17] = {0};
        int tc = t >> 4, th = t & 15, tot = 0;
        if (tc > 1 || th > 3) return NULL;
        for (int i = 1; i <= 16; ++i) { bits[i] = sp[o++]; tot += bits[i]; }
        if (o + (size_t)tot > sl) return NULL;
        sdc_huff_build(tc == 0 ? &d->dc_huff[th] : &d->ac_huff[th], bits, sp + o, tot);
        o += (size_t)tot;
      }
    } else if (m == 0xC0u) {
      if (sl < 6 || sp[0] != 8) return NULL;
      d->height = ((uint32_t)sp[1] << 8) | sp[2];
      d->width  = ((uint32_t)sp[3] << 8) | sp[4];
      d->num_comps = sp[5];
      if (d->num_comps != 3) { if (out_reject) *out_reject = 4; return NULL; }
      if (d->width < 256u || d->height < 256u) { if (out_reject) *out_reject = 5; return NULL; }
      if (sl < (size_t)(6 + d->num_comps * 3)) return NULL;
      d->max_h = 1; d->max_v = 1;
      for (int c = 0; c < d->num_comps; ++c) {
        d->comps[c].id = sp[6 + c * 3];
        d->comps[c].h_samp = sp[7 + c * 3] >> 4;
        d->comps[c].v_samp = sp[7 + c * 3] & 15;
        d->comps[c].q_id = sp[8 + c * 3];
        if (d->comps[c].h_samp < 1 || d->comps[c].h_samp > 4 ||
            d->comps[c].v_samp < 1 || d->comps[c].v_samp > 4 ||
            d->comps[c].q_id > 3) return NULL;
        if (d->comps[c].h_samp > d->max_h) d->max_h = d->comps[c].h_samp;
        if (d->comps[c].v_samp > d->max_v) d->max_v = d->comps[c].v_samp;
      }
      if (d->comps[0].id == 'R' && d->comps[1].id == 'G' && d->comps[2].id == 'B') {
        *out_rgb_ids = 1;
      }
      d->mcu_w = (int)((d->width  + (uint32_t)(d->max_h * 8) - 1u) / (uint32_t)(d->max_h * 8));
      d->mcu_h = (int)((d->height + (uint32_t)(d->max_v * 8) - 1u) / (uint32_t)(d->max_v * 8));
      sof_seen = 1;
    } else if (m == 0xC2u) {
      if (out_reject) *out_reject = 2;
      return NULL; /* Progressive handled by fast early-exit DC scan in fp_jpeg.c */
    } else if (m == 0xDAu) {
      if (!sof_seen) return NULL;
      if (d->restart_interval != 0) { if (out_reject) *out_reject = 3; return NULL; }
      if (sl < 1 || sp[0] != 3 || sl < (size_t)(1 + sp[0] * 2 + 3)) { if (out_reject) *out_reject = 7; return NULL; }
      for (int i = 0; i < 3; ++i) {
        int found = 0;
        for (int c = 0; c < 3; ++c) {
          if (d->comps[c].id == sp[1 + i * 2]) {
            d->comps[c].dc_id = sp[2 + i * 2] >> 4;
            d->comps[c].ac_id = sp[2 + i * 2] & 15;
            found = 1;
            break;
          }
        }
        if (!found) return NULL;
      }
      for (int c = 0; c < 3; ++c) {
        if (!d->qvalid[d->comps[c].q_id] ||
            !d->dc_huff[d->comps[c].dc_id].valid ||
            !d->ac_huff[d->comps[c].ac_id].valid) return NULL;
      }
      *out_se = sdc_skip_scan_to_marker(p, end);
      if (out_reject) *out_reject = 0;
      return p;
    }
  }
  return NULL;
}

static int32_t sdc_decode_common(
    const uint8_t* data,
    size_t len,
    FpHist* hist,
    FpL1Hist* l1,
    FpImageInfo* info) {
  SdcDec* dec = (SdcDec*)malloc(sizeof(SdcDec));
  if (!dec) return FP_ERR_ALLOC;

  FpSyncDcDiag diag;
  memset(&diag, 0, sizeof(diag));
  diag.threads = SYNCDC_THREADS;

  if (sdc_online_cpus() < SYNCDC_THREADS) {
    diag.reject_code = 8;
    pthread_mutex_lock(&g_sdc_pool.api_mu);
    g_sdc_last_diag = diag;
    pthread_mutex_unlock(&g_sdc_pool.api_mu);
    free(dec);
    return FP_ERR_UNSUPPORTED_FMT;
  }

  const uint8_t* se = NULL;
  int is_rgb_ids = 0;
  int reject_code = 1;
  const uint8_t* ss = sdc_parse_header(data, len, dec, &se, &is_rgb_ids, &reject_code);
  diag.width = dec->width;
  diag.height = dec->height;
  if (!ss || !se) {
    diag.reject_code = reject_code;
    pthread_mutex_lock(&g_sdc_pool.api_mu);
    g_sdc_last_diag = diag;
    pthread_mutex_unlock(&g_sdc_pool.api_mu);
    free(dec);
    return FP_ERR_UNSUPPORTED_FMT;
  }
  diag.scan_bytes = (size_t)(se - ss);
  if (diag.scan_bytes < (size_t)SYNCDC_MIN_SCAN_B) {
    diag.reject_code = 6;
    pthread_mutex_lock(&g_sdc_pool.api_mu);
    g_sdc_last_diag = diag;
    pthread_mutex_unlock(&g_sdc_pool.api_mu);
    free(dec);
    return FP_ERR_UNSUPPORTED_FMT;
  }

  SdcMcuMap mm;
  mm.nb = 0;
  for (int c = 0; c < dec->num_comps; ++c) {
    int nb = dec->comps[c].h_samp * dec->comps[c].v_samp;
    if (mm.nb + nb > 16) { free(dec); return FP_ERR_UNSUPPORTED_FMT; }
    for (int i = 0; i < nb; ++i) mm.comp_idx[mm.nb++] = (uint8_t)c;
  }

  uint64_t total_blks_u64 = (uint64_t)dec->mcu_w * (uint64_t)dec->mcu_h * (uint64_t)mm.nb;
  if (total_blks_u64 == 0 || total_blks_u64 > 16000000ULL) {
    free(dec);
    return FP_ERR_UNSUPPORTED_FMT;
  }
  int total_blks = (int)total_blks_u64;
  int cap = total_blks + 4096;

  size_t slen = (size_t)(se - ss);
  const uint8_t* bounds[SYNCDC_THREADS + 1];
  bounds[0] = ss;
  bounds[SYNCDC_THREADS] = se;
  for (int k = 1; k < SYNCDC_THREADS; ++k) {
    bounds[k] = sdc_safe_cut(ss + (slen * (size_t)k) / (size_t)SYNCDC_THREADS, se);
  }

  int want_l1 = (l1 != NULL) ? 1 : 0;

  pthread_mutex_lock(&g_sdc_pool.api_mu);
  if (!sdc_pool_ensure(&g_sdc_pool, cap, total_blks)) {
    pthread_mutex_unlock(&g_sdc_pool.api_mu);
    free(dec);
    return FP_ERR_ALLOC;
  }

  int16_t* dc_out = g_sdc_pool.dc_out;
  g_sdc_pool.want_l1 = want_l1;
  g_sdc_pool.emit_ok = 0;
  g_sdc_pool.emit_use_rgb = (is_rgb_ids || dec->adobe_transform == 0);
  g_sdc_pool.emit_dec = dec;
  g_sdc_pool.emit_mm = mm;
  for (int c = 0; c < 3; ++c) g_sdc_pool.emit_q0[c] = (int)dec->qtables[dec->comps[c].q_id][0];

  for (int k = 0; k < SYNCDC_THREADS; ++k) {
    SdcSlice* s = &g_sdc_pool.sl[k];
    s->dec = dec; s->mm = &mm; s->ss = ss; s->se = se;
    s->start = bounds[k]; s->stop = bounds[k + 1];
    s->tid = k; s->T = SYNCDC_THREADS; s->cap = cap;
  }
  __atomic_store_n(&g_sdc_pool.done_cnt, 0, __ATOMIC_RELEASE);
  pthread_mutex_lock(&g_sdc_pool.mu);
  g_sdc_pool.job_gen++;
  pthread_cond_broadcast(&g_sdc_pool.cv);
  pthread_mutex_unlock(&g_sdc_pool.mu);

  sdc_run_slice(&g_sdc_pool, 0);
  {
    uint32_t spins = 0u;
    while (__atomic_load_n(&g_sdc_pool.done_cnt, __ATOMIC_ACQUIRE) < SYNCDC_THREADS - 1) {
      sdc_spin_wait(&spins);
    }
  }

  /* Stitch all slices k=0..T-1 with exact continuation fallback */
  diag.eligible = 1;
  diag.reject_code = 0;
  diag.mcu_blocks = mm.nb;
  diag.num_cuts = SYNCDC_THREADS - 1;
  for (int k = 1; k < SYNCDC_THREADS; ++k) {
    int ci = k - 1;
    diag.cut_offset[ci] = (size_t)(bounds[k] - ss);
    diag.picked_phase[ci] = g_sdc_pool.sl[k].phase;
    diag.n_head_ck[ci] = g_sdc_pool.sl[k].n_head;
    diag.matched_ci[ci] = g_sdc_pool.sl[k - 1].matched_next_ci;
    diag.blind_lock[ci] = (g_sdc_pool.sl[k - 1].matched_next_ci >= 0) ? 1 : 0;
    diag.fallback_used[ci] = diag.blind_lock[ci] ? 0 : 1;
    diag.fallback_rejoin[ci] = 0;
  }

  int oidx = 0;
  int16_t bpred[4] = {0, 0, 0, 0};
  int c0 = g_sdc_pool.sl[0].cnt;
  if (c0 > total_blks) c0 = total_blks;
  memcpy(dc_out, g_sdc_pool.sl[0].dc, (size_t)c0 * sizeof(int16_t));
  oidx = c0;
  memcpy(bpred, g_sdc_pool.sl[0].end_pred, sizeof(bpred));
  int cur_blk = g_sdc_pool.sl[0].end_blk;
  SdcBits fb = g_sdc_pool.sl[0].end_bits;

  for (int k = 1; k < SYNCDC_THREADS; ++k) {
    if (g_sdc_pool.sl[k - 1].matched_next_ci >= 0) {
      int ci = g_sdc_pool.sl[k - 1].matched_next_ci;
      int s0 = g_sdc_pool.sl[k].head_idx[ci];
      int16_t wlast[4] = {0, 0, 0, 0};
      int wb = g_sdc_pool.sl[k].phase;
      for (int q = 0; q < s0; ++q) {
        wlast[mm.comp_idx[wb]] = g_sdc_pool.sl[k].dc[q];
        wb = (wb + 1) % mm.nb;
      }
      int16_t off[4];
      for (int c = 0; c < 3; ++c) off[c] = (int16_t)(bpred[c] - wlast[c]);
      int slc = g_sdc_pool.sl[k].cnt - s0;
      if (oidx + slc > total_blks) slc = total_blks - oidx;
      for (int q = 0; q < slc; ++q) {
        int qc = mm.comp_idx[wb];
        dc_out[oidx + q] = (int16_t)(g_sdc_pool.sl[k].dc[s0 + q] + off[qc]);
        wb = (wb + 1) % mm.nb;
      }
      for (int c = 0; c < 3; ++c) bpred[c] = (int16_t)(g_sdc_pool.sl[k].end_pred[c] + off[c]);
      cur_blk = g_sdc_pool.sl[k].end_blk;
      fb = g_sdc_pool.sl[k].end_bits;
      oidx += slc;
    } else {
      int is_last = (k + 1 == SYNCDC_THREADS);
      int fb_post = 0;
      const uint8_t* hstop = is_last ? se
          : ((bounds[k + 1] + SYNCDC_BURN_B + 1536 < se) ? (bounds[k + 1] + SYNCDC_BURN_B + 1536) : se);
      while (oidx < total_blks && (is_last || (!fb.hit_marker && fb.ptr < hstop))) {
        int c = mm.comp_idx[cur_blk];
        int16_t df = 0;
        if (!sdc_dec_fast(&fb, &dec->dc_huff[dec->comps[c].dc_id], &dec->ac_huff[dec->comps[c].ac_id], &df)) break;
        bpred[c] = (int16_t)(bpred[c] + df);
        dc_out[oidx++] = bpred[c];
        cur_blk = (cur_blk + 1) % mm.nb;
        if ((fb.hit_marker || fb.ptr >= fb.end) && ++fb_post >= 32) break;
        if (!is_last && !fb.hit_marker && fb.ptr >= bounds[k + 1] + SYNCDC_BURN_B - 16 &&
            g_sdc_pool.sl[k + 1].n_head > 0) {
          SdcCheckpoint cur = sdc_canon(&fb, ss, (uint8_t)cur_blk);
          for (int ci = 0; ci < g_sdc_pool.sl[k + 1].n_head; ++ci) {
            if (sdc_ck_eq(cur, g_sdc_pool.sl[k + 1].head_ck[ci])) {
              g_sdc_pool.sl[k].matched_next_ci = ci;
              diag.fallback_rejoin[k - 1] = 1;
              goto next_slice;
            }
          }
        }
      }
next_slice:;
    }
  }
  g_sdc_last_diag = diag;

  if (want_l1) {
    int ok = (oidx >= total_blks) ? 1 : 0;
    g_sdc_pool.emit_ok = ok;
    __atomic_store_n(&g_sdc_pool.done_cnt, 0, __ATOMIC_RELEASE);
    sdc_pool_barrier(&g_sdc_pool);
    if (ok) {
      sdc_emit_l1_chunk(&g_sdc_pool, 0);
    }
    {
      uint32_t spins = 0u;
      while (__atomic_load_n(&g_sdc_pool.done_cnt, __ATOMIC_ACQUIRE) < SYNCDC_THREADS - 1) {
        sdc_spin_wait(&spins);
      }
    }
    if (!ok) {
      pthread_mutex_unlock(&g_sdc_pool.api_mu);
      free(dec);
      return FP_ERR_CORRUPT_DATA;
    }

    /* NEON-accelerated merge of 4 x 64 KiB thread-local L1 histograms (~8 us) */
    const FpL1Bin* b0 = g_sdc_pool.l1_bins[0];
    const FpL1Bin* b1 = g_sdc_pool.l1_bins[1];
    const FpL1Bin* b2 = g_sdc_pool.l1_bins[2];
    const FpL1Bin* b3 = g_sdc_pool.l1_bins[3];
    FpL1Bin* dst = l1->bins;
    for (uint32_t i = 0; i < 4096u; ++i) {
#if defined(FP_INTERNAL_NEON)
      uint32x4_t s01 = vaddq_u32(vld1q_u32(&b0[i].w), vld1q_u32(&b1[i].w));
      uint32x4_t s23 = vaddq_u32(vld1q_u32(&b2[i].w), vld1q_u32(&b3[i].w));
      vst1q_u32(&dst[i].w, vaddq_u32(s01, s23));
#else
      dst[i].w = b0[i].w + b1[i].w + b2[i].w + b3[i].w;
      dst[i].r = b0[i].r + b1[i].r + b2[i].r + b3[i].r;
      dst[i].g = b0[i].g + b1[i].g + b2[i].g + b3[i].g;
      dst[i].b = b0[i].b + b1[i].b + b2[i].b + b3[i].b;
#endif
    }
    uint32_t tot = 0u, cd = 0u;
    for (int k = 0; k < SYNCDC_THREADS; ++k) {
      tot += g_sdc_pool.l1_total[k];
      cd |= g_sdc_pool.l1_chroma[k];
    }
    l1->total_pixels = tot;
    l1->chroma_diff = cd;
    l1->exact_overflow = 1;
    if (cd == 0u) {
      for (uint32_t v = 0; v < 256u; ++v) {
        l1->gray[v] = g_sdc_pool.l1_gray[0][v] + g_sdc_pool.l1_gray[1][v] +
                      g_sdc_pool.l1_gray[2][v] + g_sdc_pool.l1_gray[3][v];
      }
    }
    pthread_mutex_unlock(&g_sdc_pool.api_mu);

    if (info) {
      info->width = dec->width;
      info->height = dec->height;
      info->sampled_pixels = l1->total_pixels;
      info->format = FP_FMT_JPEG_SYNCDC;
    }
    free(dec);
    return FP_OK;
  }

  /* Legacy 5-bit FpHist path */
  if (oidx < total_blks) {
    pthread_mutex_unlock(&g_sdc_pool.api_mu);
    free(dec);
    return FP_ERR_CORRUPT_DATA;
  }

  int q0[3];
  for (int c = 0; c < 3; ++c) q0[c] = (int)dec->qtables[dec->comps[c].q_id][0];
  int bi = 0;
  int use_rgb = (is_rgb_ids || dec->adobe_transform == 0);
  for (int my = 0; my < dec->mcu_h; ++my) {
    int base_py = my * dec->max_v * 8;
    for (int mx = 0; mx < dec->mcu_w; ++mx) {
      int base_px = mx * dec->max_h * 8;
      uint8_t cv[3][16];
      int cc[3] = {0, 0, 0};
      for (int j = 0; j < mm.nb; ++j) {
        int c = mm.comp_idx[j];
        cv[c][cc[c]++] = sdc_clamp_u8(((dc_out[bi++] * q0[c] + 4) >> 3) + 128);
      }
      for (int vy = 0; vy < dec->max_v; ++vy) {
        if ((uint32_t)(base_py + vy * 8) >= dec->height) continue;
        for (int hx = 0; hx < dec->max_h; ++hx) {
          if ((uint32_t)(base_px + hx * 8) >= dec->width) continue;
          int yv = cv[0][vy * dec->max_h + hx];
          int u  = cv[1][(vy * dec->comps[1].v_samp / dec->max_v) * dec->comps[1].h_samp +
                         (hx * dec->comps[1].h_samp / dec->max_h)];
          int v  = cv[2][(vy * dec->comps[2].v_samp / dec->max_v) * dec->comps[2].h_samp +
                         (hx * dec->comps[2].h_samp / dec->max_h)];
          uint8_t r8, g8, b8;
          if (use_rgb) {
            r8 = (uint8_t)yv; g8 = (uint8_t)u; b8 = (uint8_t)v;
          } else {
            int cb = u - 128, cr = v - 128;
            r8 = sdc_clamp_u8(yv + ((91881 * cr + 32768) >> 16));
            g8 = sdc_clamp_u8(yv - ((22554 * cb + 46802 * cr + 32768) >> 16));
            b8 = sdc_clamp_u8(yv + ((116130 * cb + 32768) >> 16));
          }
          fp_hist_add_rgb(hist, r8, g8, b8);
        }
      }
    }
  }
  pthread_mutex_unlock(&g_sdc_pool.api_mu);

  if (info) {
    info->width = dec->width;
    info->height = dec->height;
    info->sampled_pixels = hist->total_pixels;
    info->format = FP_FMT_JPEG_SYNCDC;
  }

  free(dec);
  return FP_OK;
}

int32_t fp_decode_jpeg_syncdc_to_hist(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpHist* hist,
    FpImageInfo* info) {
  (void)flags;
  return sdc_decode_common(data, len, hist, NULL, info);
}

int32_t fp_decode_jpeg_syncdc_to_l1(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpL1Hist* l1,
    FpImageInfo* info) {
  (void)flags;
  return sdc_decode_common(data, len, NULL, l1, info);
}

#endif
