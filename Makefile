CC       ?= clang
CFLAGS   ?= -O3 -std=c99 -Wall -Wextra -fPIC -Iinclude -Isrc
LDFLAGS  ?= -lm -lpthread

UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
  SHLIB := libfastpalette.dylib
  SHFLAGS := -dynamiclib -install_name @rpath/$(SHLIB)
else
  SHLIB := libfastpalette.so
  SHFLAGS := -shared
endif

SRCS := src/fast_palette.c \
        src/fp_quantize.c \
        src/fp_oklab_pca.c \
        src/fp_jpeg.c \
        src/fp_syncdc.c \
        src/fp_png.c \
        src/fp_extra_formats.c \
        src/fp_ambil1.c

OBJS := $(patsubst src/%.c,build/obj/%.o,$(SRCS))

.PHONY: all clean test asan node stats

all: build/$(SHLIB) build/libfastpalette.a

build:
	@mkdir -p build

build/obj:
	@mkdir -p build/obj

build/$(SHLIB): $(SRCS) include/fast_palette.h src/fp_internal.h | build
	$(CC) $(CFLAGS) $(SHFLAGS) $(SRCS) -o $@ $(LDFLAGS)

build/libfastpalette.a: $(OBJS) | build
	ar rcs $@ $(OBJS)

build/obj/%.o: src/%.c include/fast_palette.h src/fp_internal.h | build/obj
	$(CC) $(CFLAGS) -c $< -o $@

test: build/$(SHLIB) build/libfastpalette.a
	$(CC) $(CFLAGS) tests/test_core.c build/libfastpalette.a -o build/test_core $(LDFLAGS)
	./build/test_core

stats:
	python3 benchmarks/repro/analyze_stats.py

asan: | build
	$(CC) -O2 -g -std=c99 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
	  -Iinclude -Isrc $(SRCS) tests/test_core.c -o build/test_core_asan $(LDFLAGS)
	./build/test_core_asan

node: build/$(SHLIB)
	@NODE_INC=$$(node -e "console.log(require('path').resolve(process.execPath, '../../include/node'))"); \
	if [ "$(UNAME_S)" = "Darwin" ]; then \
	  $(CC) -O3 -std=c99 -fPIC -Iinclude -I"$$NODE_INC" -undefined dynamic_lookup -bundle \
	    bindings/node/addon.c $(SRCS) -o bindings/node/fastpalette.node $(LDFLAGS); \
	else \
	  $(CC) -O3 -std=c99 -fPIC -Iinclude -I"$$NODE_INC" -shared \
	    bindings/node/addon.c $(SRCS) -o bindings/node/fastpalette.node $(LDFLAGS); \
	fi

clean:
	rm -rf build src/*.o bindings/node/fastpalette.node bindings/java/*.class
