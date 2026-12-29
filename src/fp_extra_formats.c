#include "fp_internal.h"

#include <stdlib.h>

/* ================= Zero-Dependency Streaming GIF Decoder (GIF87a / GIF89a) ================= */
/* Decodes the first frame's LZW palette indices directly into counts[256] — zero RGBA framebuffer! */

static inline uint16_t rd_le16(const uint8_t* p) {
  return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline uint32_t rd_le32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

typedef struct {
  const uint8_t* ptr;
  const uint8_t* end;
  uint32_t       bitbuf;
  int            nbits;
  uint8_t        sub_rem;
  int            done;
} GifBits;

static inline int gif_next_byte(GifBits* g) {
  while (g->sub_rem == 0) {
    if (g->ptr >= g->end) { g->done = 1; return -1; }
    uint8_t sz = *g->ptr++;
    if (sz == 0) { g->done = 1; return -1; }
    g->sub_rem = sz;
  }
  if (g->ptr >= g->end) { g->done = 1; return -1; }
  g->sub_rem--;
  return *g->ptr++;
}

static inline int gif_read_code(GifBits* g, int code_size) {
  while (g->nbits < code_size) {
    int byte = gif_next_byte(g);
    if (byte < 0) return -1;
    g->bitbuf |= (uint32_t)byte << g->nbits;
    g->nbits += 8;
  }
  int code = (int)(g->bitbuf & ((1u << code_size) - 1u));
  g->bitbuf >>= code_size;
  g->nbits -= code_size;
  return code;
}

int32_t fp_decode_gif_to_hist(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpHist* hist,
    FpImageInfo* info) {
  if (!data || len < 14 || (memcmp(data, "GIF87a", 6) != 0 && memcmp(data, "GIF89a", 6) != 0)) {
    return FP_ERR_UNSUPPORTED_FMT;
  }
  const uint8_t* p = data + 6;
  const uint8_t* end = data + len;

  uint16_t screen_w = rd_le16(p);
  uint16_t screen_h = rd_le16(p + 2);
  uint8_t packed = p[4];
  p += 7;
  if (screen_w == 0 || screen_h == 0) return FP_ERR_CORRUPT_DATA;

  const uint8_t* gct = NULL;
  int gct_size = 0;
  if (packed & 0x80u) {
    gct_size = 1 << ((packed & 0x07u) + 1);
    if ((size_t)(end - p) < (size_t)gct_size * 3u) return FP_ERR_CORRUPT_DATA;
    gct = p;
    p += (size_t)gct_size * 3u;
  }

  int has_trans = 0;
  int trans_idx = -1;
  int ignore_alpha = (flags & FP_FLAG_IGNORE_TRANSPARENT) ? 1 : 0;

  while (p < end) {
    uint8_t intro = *p++;
    if (intro == 0x3Bu) {
      break; /* Trailer */
    } else if (intro == 0x21u) {
      /* Extension block */
      if (p >= end) return FP_ERR_CORRUPT_DATA;
      uint8_t label = *p++;
      if (label == 0xF9u && p < end && p[0] == 4u && (size_t)(end - p) >= 6u) {
        /* Graphic Control Extension */
        has_trans = (p[1] & 0x01u) ? 1 : 0;
        trans_idx = p[4];
        p += 6u;
      } else {
        while (p < end) {
          uint8_t sz = *p++;
          if (sz == 0) break;
          if ((size_t)(end - p) < (size_t)sz) return FP_ERR_CORRUPT_DATA;
          p += sz;
        }
      }
    } else if (intro == 0x2Cu) {
      /* Image Descriptor (first frame) */
      if ((size_t)(end - p) < 9u) return FP_ERR_CORRUPT_DATA;
      uint16_t iw = rd_le16(p + 4);
      uint16_t ih = rd_le16(p + 6);
      uint8_t ipacked = p[8];
      p += 9;
      if (iw == 0 || ih == 0) return FP_ERR_CORRUPT_DATA;

      const uint8_t* ct = gct;
      int ct_size = gct_size;
      if (ipacked & 0x80u) {
        ct_size = 1 << ((ipacked & 0x07u) + 1);
        if ((size_t)(end - p) < (size_t)ct_size * 3u) return FP_ERR_CORRUPT_DATA;
        ct = p;
        p += (size_t)ct_size * 3u;
      }
      if (!ct || ct_size <= 0) return FP_ERR_CORRUPT_DATA;

      if (p >= end) return FP_ERR_CORRUPT_DATA;
      int min_cs = *p++;
      if (min_cs < 2 || min_cs > 8) return FP_ERR_CORRUPT_DATA;

      int clear_code = 1 << min_cs;
      int eoi_code = clear_code + 1;
      int code_size = min_cs + 1;
      int next_code = eoi_code + 1;
      int max_code = 1 << code_size;

      /* Compact stack-safe LZW dictionary (~16 KB total, zero full RGBA buffer!) */
      int16_t prefix[4096];
      uint8_t suffix[4096];
      uint8_t first_char[4096];
      uint32_t counts[256];
      memset(counts, 0, sizeof(counts));

      for (int i = 0; i < clear_code; ++i) {
        prefix[i] = -1;
        suffix[i] = (uint8_t)i;
        first_char[i] = (uint8_t)i;
      }
      /* Track per-code histogram lazily via stack unwind only for small codes, or fast direct loop */
      uint8_t stack[4096];
      uint64_t total_px = (uint64_t)iw * (uint64_t)ih;
      uint64_t emitted = 0;

      GifBits gb;
      gb.ptr = p;
      gb.end = end;
      gb.bitbuf = 0;
      gb.nbits = 0;
      gb.sub_rem = 0;
      gb.done = 0;

      int prev_code = -1;
      for (;;) {
        int code = gif_read_code(&gb, code_size);
        if (code < 0 || code == eoi_code) break;
        if (code == clear_code) {
          code_size = min_cs + 1;
          next_code = eoi_code + 1;
          max_code = 1 << code_size;
          prev_code = -1;
          continue;
        }

        int cur = code;
        int top = 0;
        if (prev_code < 0) {
          if (cur >= clear_code) continue;
          counts[cur]++;
          emitted++;
          prev_code = cur;
          continue;
        }
        if (cur >= next_code) {
          if (cur > next_code) break; /* invalid LZW stream */
          if (top < 4096) stack[top++] = first_char[prev_code];
          cur = prev_code;
        }
        while (cur >= clear_code && top < 4096) {
          stack[top++] = suffix[cur];
          cur = prefix[cur];
          if (cur < 0) break;
        }
        if (cur < 0 || cur >= 256) break;
        uint8_t fc = (uint8_t)cur;
        if (top < 4096) stack[top++] = fc;
        for (int i = 0; i < top; ++i) {
          counts[stack[i]]++;
        }
        emitted += (uint64_t)top;

        if (next_code < 4096) {
          prefix[next_code] = (int16_t)prev_code;
          suffix[next_code] = fc;
          first_char[next_code] = first_char[prev_code];
          next_code++;
          if (next_code == max_code && code_size < 12) {
            code_size++;
            max_code = 1 << code_size;
          }
        }
        prev_code = code;
        if (emitted >= total_px) break;
      }

      for (int i = 0; i < ct_size; ++i) {
        uint32_t cnt = counts[i];
        if (cnt == 0u) continue;
        if (ignore_alpha && has_trans && i == trans_idx) continue;
        fp_hist_add_rgb_w(hist, ct[i * 3], ct[i * 3 + 1], ct[i * 3 + 2], cnt);
      }

      if (info) {
        info->width = screen_w;
        info->height = screen_h;
        info->sampled_pixels = hist->total_pixels;
        info->format = FP_FMT_GIF_INDEXED;
      }
      return (hist->total_pixels > 0u) ? FP_OK : FP_ERR_NO_PIXELS;
    } else {
      return FP_ERR_CORRUPT_DATA;
    }
  }
  return FP_ERR_CORRUPT_DATA;
}

/* ================= Zero-Dependency Streaming Uncompressed BMP Decoder ================= */
/* Supports 8-bit indexed, 24-bit BGR, and 32-bit BGRA/BI_BITFIELDS BMPs with zero framebuffer copy. */

int32_t fp_decode_bmp_to_hist(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpHist* hist,
    FpImageInfo* info) {
  if (!data || len < 54 || data[0] != 'B' || data[1] != 'M') {
    return FP_ERR_UNSUPPORTED_FMT;
  }
  uint32_t pixel_off = rd_le32(data + 10);
  uint32_t dib_size = rd_le32(data + 14);
  if (dib_size < 40 || 14u + dib_size > len || pixel_off >= len) {
    return FP_ERR_CORRUPT_DATA;
  }

  int32_t raw_w = (int32_t)rd_le32(data + 18);
  int32_t raw_h = (int32_t)rd_le32(data + 22);
  uint16_t planes = rd_le16(data + 26);
  uint16_t bpp = rd_le16(data + 28);
  uint32_t compression = rd_le32(data + 30);

  if (raw_w <= 0 || raw_h == 0 || planes != 1) return FP_ERR_CORRUPT_DATA;
  if (raw_w > 65536 || raw_h == INT32_MIN) return FP_ERR_UNSUPPORTED_FMT;
  uint32_t w = (uint32_t)raw_w;
  uint32_t h = (raw_h < 0) ? (uint32_t)(-raw_h) : (uint32_t)raw_h;
  if (h > 65536u) return FP_ERR_UNSUPPORTED_FMT;
  if (compression != 0u && !(compression == 3u && bpp == 32u)) {
    return FP_ERR_UNSUPPORTED_FMT;
  }
  if (bpp == 32u && compression == 3u) {
    /* Verify BI_BITFIELDS masks match exact BGRA layout (reject shifted/RGBA/ARGB/10-bit masks) */
    if (len < 14u + 40u + 12u) return FP_ERR_CORRUPT_DATA;
    uint32_t rmask = rd_le32(data + 54);
    uint32_t gmask = rd_le32(data + 58);
    uint32_t bmask = rd_le32(data + 62);
    if (rmask != 0x00FF0000u || gmask != 0x0000FF00u || bmask != 0x000000FFu) {
      return FP_ERR_UNSUPPORTED_FMT;
    }
  }
  if (bpp != 8u && bpp != 24u && bpp != 32u) {
    return FP_ERR_UNSUPPORTED_FMT;
  }

  uint64_t row_bits = (uint64_t)w * (uint64_t)bpp;
  uint64_t row_stride64 = ((row_bits + 31ULL) / 32ULL) * 4ULL;
  if (row_stride64 == 0 || row_stride64 > (len - pixel_off) / (uint64_t)h) {
    return FP_ERR_CORRUPT_DATA;
  }
  size_t row_stride = (size_t)row_stride64;
  uint64_t total_px = (uint64_t)w * (uint64_t)h;
  uint32_t stride = (total_px <= 262144ULL || (flags & FP_FLAG_FORCE_FULL_DECODE))
      ? ((total_px > 16000000ULL) ? (uint32_t)(1ULL + total_px / 16000000ULL) : 1u)
      : (total_px <= 2200000ULL ? 2u : 4u);

  const uint8_t* pixels = data + pixel_off;
  int ignore_alpha = (flags & FP_FLAG_IGNORE_TRANSPARENT) ? 1 : 0;

  if (bpp == 8u) {
    uint32_t clr_used = rd_le32(data + 46);
    uint32_t pal_n = (clr_used == 0u || clr_used > 256u) ? 256u : clr_used;
    size_t pal_off = 14u + (size_t)dib_size;
    if (pal_off + (size_t)pal_n * 4u > len) return FP_ERR_CORRUPT_DATA;
    const uint8_t* pal = data + pal_off;
    uint32_t counts[256];
    memset(counts, 0, sizeof(counts));
    for (uint32_t y = 0; y < h; y += stride) {
      const uint8_t* row = pixels + (size_t)y * row_stride;
      for (uint32_t x = 0; x < w; x += stride) {
        uint8_t idx = row[x];
        if (idx < pal_n) counts[idx]++;
      }
    }
    for (uint32_t i = 0; i < pal_n; ++i) {
      if (counts[i] == 0u) continue;
      fp_hist_add_rgb_w(hist, pal[i * 4u + 2u], pal[i * 4u + 1u], pal[i * 4u], counts[i]);
    }
  } else if (bpp == 24u) {
    for (uint32_t y = 0; y < h; y += stride) {
      const uint8_t* row = pixels + (size_t)y * row_stride;
      for (uint32_t x = 0; x < w; x += stride) {
        size_t o = (size_t)x * 3u;
        fp_hist_add_rgb(hist, row[o + 2u], row[o + 1u], row[o]);
      }
    }
  } else {
    /* 32-bit BGRA (treat all-zero alpha as opaque RGBX BMP) */
    int has_nonzero_alpha = 0;
    if (ignore_alpha) {
      for (uint32_t y = 0; y < h && !has_nonzero_alpha; y += stride * 4u) {
        const uint8_t* row = pixels + (size_t)y * row_stride;
        for (uint32_t x = 0; x < w; x += stride * 4u) {
          if (row[(size_t)x * 4u + 3u] != 0u) { has_nonzero_alpha = 1; break; }
        }
      }
    }
    for (uint32_t y = 0; y < h; y += stride) {
      const uint8_t* row = pixels + (size_t)y * row_stride;
      for (uint32_t x = 0; x < w; x += stride) {
        size_t o = (size_t)x * 4u;
        if (ignore_alpha && has_nonzero_alpha && row[o + 3u] < 128u) continue;
        fp_hist_add_rgb(hist, row[o + 2u], row[o + 1u], row[o]);
      }
    }
  }

  if (info) {
    info->width = w;
    info->height = h;
    info->sampled_pixels = hist->total_pixels;
    info->format = FP_FMT_BMP_STREAMING;
  }
  return (hist->total_pixels > 0u) ? FP_OK : FP_ERR_NO_PIXELS;
}
