#include <node_api.h>
#include "fast_palette.h"

#include <stdio.h>
#include <stdlib.h>

static napi_value fp_napi_version(napi_env env, napi_callback_info info) {
  (void)info;
  napi_value out;
  napi_create_string_utf8(env, fp_version(), NAPI_AUTO_LENGTH, &out);
  return out;
}

static napi_value build_result(
    napi_env env, const FpColor* colors, uint32_t count, const FpImageInfo* info) {
  napi_value obj, arr;
  napi_create_object(env, &obj);
  napi_create_array_with_length(env, count, &arr);

  for (uint32_t i = 0; i < count; ++i) {
    napi_value item, v;
    napi_create_object(env, &item);

    napi_create_uint32(env, colors[i].argb, &v);
    napi_set_named_property(env, item, "argb", v);

    char hex[8];
    snprintf(hex, sizeof(hex), "#%02X%02X%02X",
             (colors[i].argb >> 16) & 0xFFu,
             (colors[i].argb >> 8) & 0xFFu,
             colors[i].argb & 0xFFu);
    napi_create_string_utf8(env, hex, 7, &v);
    napi_set_named_property(env, item, "hex", v);

    napi_create_uint32(env, colors[i].population, &v);
    napi_set_named_property(env, item, "population", v);

    napi_create_double(env, colors[i].L, &v);
    napi_set_named_property(env, item, "L", v);
    napi_create_double(env, colors[i].a, &v);
    napi_set_named_property(env, item, "a", v);
    napi_create_double(env, colors[i].b, &v);
    napi_set_named_property(env, item, "b", v);
    napi_create_double(env, colors[i].chroma, &v);
    napi_set_named_property(env, item, "chroma", v);

    napi_set_element(env, arr, i, item);
  }

  napi_value v;
  napi_set_named_property(env, obj, "colors", arr);
  napi_create_uint32(env, info->width, &v);
  napi_set_named_property(env, obj, "width", v);
  napi_create_uint32(env, info->height, &v);
  napi_set_named_property(env, obj, "height", v);
  napi_create_uint32(env, info->sampled_pixels, &v);
  napi_set_named_property(env, obj, "sampledPixels", v);
  napi_create_uint32(env, info->format, &v);
  napi_set_named_property(env, obj, "format", v);
  return obj;
}

static napi_value fp_napi_extract_encoded(napi_env env, napi_callback_info cbinfo) {
  size_t argc = 3;
  napi_value argv[3];
  napi_get_cb_info(env, cbinfo, &argc, argv, NULL, NULL);
  if (argc < 1) {
    napi_throw_type_error(env, NULL, "Expected Buffer/Uint8Array as first argument");
    return NULL;
  }

  void* data = NULL;
  size_t len = 0;
  bool is_buf = false;
  napi_is_buffer(env, argv[0], &is_buf);
  if (is_buf) {
    napi_get_buffer_info(env, argv[0], &data, &len);
  } else {
    napi_typedarray_type ttype;
    napi_value arrbuf;
    size_t byte_off = 0;
    if (napi_get_typedarray_info(env, argv[0], &ttype, &len, &data, &arrbuf, &byte_off) != napi_ok) {
      napi_throw_type_error(env, NULL, "First argument must be a Buffer or Uint8Array");
      return NULL;
    }
  }

  uint32_t max_colors = 16u;
  uint32_t flags = FP_FLAG_DEFAULT_FAST;
  if (argc >= 2) napi_get_value_uint32(env, argv[1], &max_colors);
  if (argc >= 3) napi_get_value_uint32(env, argv[2], &flags);
  if (max_colors < 1u) max_colors = 1u;
  if (max_colors > FP_MAX_COLORS) max_colors = FP_MAX_COLORS;

  FpColor colors[FP_MAX_COLORS];
  uint32_t count = 0;
  FpImageInfo info;
  int32_t rc = fp_quantize_encoded((const uint8_t*)data, len, max_colors, flags, colors, &count, &info);
  if (rc != FP_OK) {
    char msg[64];
    snprintf(msg, sizeof(msg), "fp_quantize_encoded failed (%d)", rc);
    napi_throw_error(env, NULL, msg);
    return NULL;
  }
  return build_result(env, colors, count, &info);
}

static napi_value fp_napi_shutdown_pool(napi_env env, napi_callback_info info) {
  (void)info;
  fp_jpeg_pool_shutdown();
  napi_value undef;
  napi_get_undefined(env, &undef);
  return undef;
}

static napi_value init(napi_env env, napi_value exports) {
  napi_value fn;
  napi_create_function(env, "version", NAPI_AUTO_LENGTH, fp_napi_version, NULL, &fn);
  napi_set_named_property(env, exports, "version", fn);
  napi_create_function(env, "extractEncodedRaw", NAPI_AUTO_LENGTH, fp_napi_extract_encoded, NULL, &fn);
  napi_set_named_property(env, exports, "extractEncodedRaw", fn);
  napi_create_function(env, "shutdownPool", NAPI_AUTO_LENGTH, fp_napi_shutdown_pool, NULL, &fn);
  napi_set_named_property(env, exports, "shutdownPool", fn);
  return exports;
}

NAPI_MODULE(NODE_GYP_MODULE_NAME, init)
