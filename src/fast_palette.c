#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#  define _POSIX_C_SOURCE 200112L
#endif

#include "fp_internal.h"

#include <stdlib.h>

#if defined(_WIN32)
#  include <malloc.h>
#endif

FP_EXPORT const char* fp_version(void) {
  return "0.2.1";
}

static inline uint32_t compute_safe_stride(size_t pixel_count) {
  if (pixel_count <= 16000000u) return 1u;
  return (uint32_t)(1u + pixel_count / 16000000u);
}

static inline int use_l1_pca(uint32_t flags) {
  return (flags & (FP_FLAG_L1_PCA | FP_FLAG_DIN99D)) != 0u;
}

FP_EXPORT int32_t fp_quantize_rgba(
    const uint8_t* rgba,
    size_t len,
    uint32_t width,
    uint32_t height,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info) {
  if (use_l1_pca(flags)) {
    return fp_quantize_oklab_pca_raw(
        rgba, len, width, height, 0, max_colors, flags, out_colors, out_count, out_info);
  }
  if (!rgba || !out_colors || !out_count || width == 0u || height == 0u || max_colors == 0u) {
    return FP_ERR_INVALID_ARGS;
  }
  size_t pixel_count = (size_t)width * (size_t)height;
  if (pixel_count == 0u || len < pixel_count * 4u) {
    return FP_ERR_INVALID_ARGS;
  }

  FpHist* h = (FpHist*)malloc(sizeof(FpHist));
  if (!h) return FP_ERR_ALLOC;
  fp_hist_init(h, max_colors);

  int ignore_alpha = (flags & FP_FLAG_IGNORE_TRANSPARENT) ? 1 : 0;
  uint32_t stride = compute_safe_stride(pixel_count);
  size_t byte_stride = (size_t)stride * 4u;
  size_t total_bytes = pixel_count * 4u;

  if (ignore_alpha) {
    for (size_t i = 0; i < total_bytes; i += byte_stride) {
      if (rgba[i + 3] < 128u) continue;
      fp_hist_add_rgb(h, rgba[i], rgba[i + 1], rgba[i + 2]);
    }
  } else {
    for (size_t i = 0; i < total_bytes; i += byte_stride) {
      fp_hist_add_rgb(h, rgba[i], rgba[i + 1], rgba[i + 2]);
    }
  }

  if (out_info) {
    out_info->width = width;
    out_info->height = height;
    out_info->sampled_pixels = h->total_pixels;
    out_info->format = FP_FMT_RAW;
  }

  int32_t status = fp_quantize_hist(h, max_colors, flags, out_colors, out_count, out_info);
  free(h);
  return status;
}

FP_EXPORT int32_t fp_quantize_bgra(
    const uint8_t* bgra,
    size_t len,
    uint32_t width,
    uint32_t height,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info) {
  if (use_l1_pca(flags)) {
    return fp_quantize_oklab_pca_raw(
        bgra, len, width, height, 1, max_colors, flags, out_colors, out_count, out_info);
  }
  if (!bgra || !out_colors || !out_count || width == 0u || height == 0u || max_colors == 0u) {
    return FP_ERR_INVALID_ARGS;
  }
  size_t pixel_count = (size_t)width * (size_t)height;
  if (pixel_count == 0u || len < pixel_count * 4u) {
    return FP_ERR_INVALID_ARGS;
  }

  FpHist* h = (FpHist*)malloc(sizeof(FpHist));
  if (!h) return FP_ERR_ALLOC;
  fp_hist_init(h, max_colors);

  int ignore_alpha = (flags & FP_FLAG_IGNORE_TRANSPARENT) ? 1 : 0;
  uint32_t stride = compute_safe_stride(pixel_count);
  size_t byte_stride = (size_t)stride * 4u;
  size_t total_bytes = pixel_count * 4u;

  if (ignore_alpha) {
    for (size_t i = 0; i < total_bytes; i += byte_stride) {
      if (bgra[i + 3] < 128u) continue;
      fp_hist_add_rgb(h, bgra[i + 2], bgra[i + 1], bgra[i]);
    }
  } else {
    for (size_t i = 0; i < total_bytes; i += byte_stride) {
      fp_hist_add_rgb(h, bgra[i + 2], bgra[i + 1], bgra[i]);
    }
  }

  if (out_info) {
    out_info->width = width;
    out_info->height = height;
    out_info->sampled_pixels = h->total_pixels;
    out_info->format = FP_FMT_RAW;
  }

  int32_t status = fp_quantize_hist(h, max_colors, flags, out_colors, out_count, out_info);
  free(h);
  return status;
}

FP_EXPORT int32_t fp_quantize_rgb(
    const uint8_t* rgb,
    size_t len,
    uint32_t width,
    uint32_t height,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info) {
  if (use_l1_pca(flags)) {
    return fp_quantize_oklab_pca_raw(
        rgb, len, width, height, 2, max_colors, flags, out_colors, out_count, out_info);
  }
  if (!rgb || !out_colors || !out_count || width == 0u || height == 0u || max_colors == 0u) {
    return FP_ERR_INVALID_ARGS;
  }
  size_t pixel_count = (size_t)width * (size_t)height;
  if (pixel_count == 0u || len < pixel_count * 3u) {
    return FP_ERR_INVALID_ARGS;
  }

  FpHist* h = (FpHist*)malloc(sizeof(FpHist));
  if (!h) return FP_ERR_ALLOC;
  fp_hist_init(h, max_colors);

  uint32_t stride = compute_safe_stride(pixel_count);
  size_t byte_stride = (size_t)stride * 3u;
  size_t total_bytes = pixel_count * 3u;

  for (size_t i = 0; i < total_bytes; i += byte_stride) {
    fp_hist_add_rgb(h, rgb[i], rgb[i + 1], rgb[i + 2]);
  }

  if (out_info) {
    out_info->width = width;
    out_info->height = height;
    out_info->sampled_pixels = h->total_pixels;
    out_info->format = FP_FMT_RAW;
  }

  int32_t status = fp_quantize_hist(h, max_colors, flags, out_colors, out_count, out_info);
  free(h);
  return status;
}

FP_EXPORT int32_t fp_quantize_argb(
    const uint32_t* argb,
    size_t pixel_count,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info) {
  if (use_l1_pca(flags)) {
    return fp_quantize_oklab_pca_raw(
        (const uint8_t*)argb, pixel_count * 4u, (uint32_t)pixel_count, 1u, 3,
        max_colors, flags, out_colors, out_count, out_info);
  }
  if (!argb || !out_colors || !out_count || pixel_count == 0u || max_colors == 0u) {
    return FP_ERR_INVALID_ARGS;
  }

  FpHist* h = (FpHist*)malloc(sizeof(FpHist));
  if (!h) return FP_ERR_ALLOC;
  fp_hist_init(h, max_colors);

  int ignore_alpha = (flags & FP_FLAG_IGNORE_TRANSPARENT) ? 1 : 0;
  uint32_t stride = compute_safe_stride(pixel_count);

  if (ignore_alpha) {
    for (size_t i = 0; i < pixel_count; i += stride) {
      uint32_t px = argb[i];
      if ((px >> 24) < 128u) continue;
      fp_hist_add_rgb(h, (uint8_t)((px >> 16) & 0xFFu), (uint8_t)((px >> 8) & 0xFFu), (uint8_t)(px & 0xFFu));
    }
  } else {
    for (size_t i = 0; i < pixel_count; i += stride) {
      uint32_t px = argb[i];
      fp_hist_add_rgb(h, (uint8_t)((px >> 16) & 0xFFu), (uint8_t)((px >> 8) & 0xFFu), (uint8_t)(px & 0xFFu));
    }
  }

  if (out_info) {
    out_info->width = (uint32_t)pixel_count;
    out_info->height = 1u;
    out_info->sampled_pixels = h->total_pixels;
    out_info->format = FP_FMT_RAW;
  }

  int32_t status = fp_quantize_hist(h, max_colors, flags, out_colors, out_count, out_info);
  free(h);
  return status;
}

FP_EXPORT int32_t fp_quantize_encoded(
    const uint8_t* data,
    size_t len,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info) {
  if (!data || len < 4u || !out_colors || !out_count || max_colors == 0u) {
    return FP_ERR_INVALID_ARGS;
  }

  int is_jpeg = (data[0] == 0xFFu && data[1] == 0xD8u);
  int is_png  = (len >= 8u && data[0] == 0x89u && data[1] == 'P' && data[2] == 'N' && data[3] == 'G');

  /* Direct-L1 64 KiB fast path: eliminates 842 KiB FpHist allocation, FP64 m2, & 5->4-bit collapse */
  if (use_l1_pca(flags) && (is_jpeg || is_png) && ((flags & FP_FLAG_SPARSE_AC) == 0u)) {
    FpL1Hist* l1 = (FpL1Hist*)malloc(sizeof(FpL1Hist));
    if (!l1) return FP_ERR_ALLOC;
    fp_l1_init(l1, max_colors);

    FpImageInfo local_info;
    memset(&local_info, 0, sizeof(local_info));
    int32_t dec_status;

    if (is_jpeg) {
      int try_parallel = ((flags & FP_FLAG_PARALLEL_JPEG) != 0u) &&
                         ((flags & FP_FLAG_FORCE_FULL_DECODE) == 0u) &&
                         len >= 32768u;
      if (try_parallel) {
        dec_status = fp_decode_jpeg_syncdc_to_l1(data, len, flags, l1, &local_info);
        if (dec_status != FP_OK) {
          fp_l1_init(l1, max_colors);
          memset(&local_info, 0, sizeof(local_info));
          dec_status = fp_decode_jpeg_to_l1(data, len, flags, l1, &local_info);
        }
      } else {
        dec_status = fp_decode_jpeg_to_l1(data, len, flags, l1, &local_info);
      }
    } else {
      dec_status = fp_decode_png_to_l1(data, len, flags, l1, &local_info);
    }

    if (dec_status != FP_OK) {
      free(l1);
      return dec_status;
    }

    local_info.sampled_pixels = l1->total_pixels;
    if (out_info) {
      *out_info = local_info;
    }

    int32_t status = fp_quantize_l1_hist(l1, max_colors, flags, out_colors, out_count, out_info);
    free(l1);
    if (status != FP_ERR_NEED_FALLBACK) {
      return status;
    }
    /* Ultra-rare fallback: >max_colors exact colors inside <max_colors coarse 4-bit bins -> use 5-bit FpHist */
  }

  FpHist* h = (FpHist*)malloc(sizeof(FpHist));
  if (!h) return FP_ERR_ALLOC;
  fp_hist_init(h, max_colors);

  FpImageInfo local_info;
  memset(&local_info, 0, sizeof(local_info));
  int32_t dec_status;

  if (is_jpeg) {
    int try_parallel = ((flags & FP_FLAG_PARALLEL_JPEG) != 0u) &&
                       ((flags & (FP_FLAG_FORCE_FULL_DECODE | FP_FLAG_SPARSE_AC)) == 0u) &&
                       len >= 32768u;
    if (try_parallel) {
      dec_status = fp_decode_jpeg_syncdc_to_hist(data, len, flags, h, &local_info);
      if (dec_status != FP_OK) {
        fp_hist_init(h, max_colors);
        memset(&local_info, 0, sizeof(local_info));
        dec_status = fp_decode_jpeg_to_hist(data, len, flags, h, &local_info);
      }
    } else {
      dec_status = fp_decode_jpeg_to_hist(data, len, flags, h, &local_info);
    }
  } else if (is_png) {
    dec_status = fp_decode_png_to_hist(data, len, flags, h, &local_info);
  } else if (len >= 14u && data[0] == 'G' && data[1] == 'I' && data[2] == 'F' &&
             data[3] == '8' && (data[4] == '7' || data[4] == '9') && data[5] == 'a') {
    dec_status = fp_decode_gif_to_hist(data, len, flags, h, &local_info);
  } else if (len >= 54u && data[0] == 'B' && data[1] == 'M') {
    dec_status = fp_decode_bmp_to_hist(data, len, flags, h, &local_info);
  } else {
    free(h);
    return FP_ERR_UNSUPPORTED_FMT;
  }

  if (dec_status != FP_OK) {
    free(h);
    return dec_status;
  }

  local_info.sampled_pixels = h->total_pixels;
  if (out_info) {
    *out_info = local_info;
  }

  int32_t status = use_l1_pca(flags)
      ? fp_quantize_oklab_pca_hist(h, max_colors, flags, out_colors, out_count, out_info)
      : fp_quantize_hist(h, max_colors, flags, out_colors, out_count, out_info);
  free(h);
  return status;
}

FP_EXPORT void* fp_aligned_alloc(size_t size) {
  if (size == 0u) return NULL;
#if defined(_WIN32)
  return _aligned_malloc(size, 64u);
#else
  void* ptr = NULL;
  if (posix_memalign(&ptr, 64u, size) != 0) return NULL;
  return ptr;
#endif
}

FP_EXPORT void fp_aligned_free(void* ptr) {
  if (!ptr) return;
#if defined(_WIN32)
  _aligned_free(ptr);
#else
  free(ptr);
#endif
}
