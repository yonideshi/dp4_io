# dp4_io - per-architecture static library, native tests and tools.
#
# A few source basenames predate the public dp4_io namespace and are retained.
BASE_PREFIX := dp4

ARCH ?= native
SIMD ?= auto
RESAMPLER ?= speex

ifeq ($(ARCH),native)
  ifeq ($(origin CC),default)
    CC := gcc
  endif
  ifeq ($(origin AR),default)
    AR := ar
  endif
  BUILD := build/native
else ifeq ($(ARCH),arm32)
  CROSS_COMPILE ?= arm-linux-gnueabihf-
  ifeq ($(origin CC),default)
    CC := $(CROSS_COMPILE)gcc
  endif
  ifeq ($(origin AR),default)
    AR := $(CROSS_COMPILE)ar
  endif
  ARCH_CFLAGS ?= -march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard
  BUILD := build/arm32
else ifeq ($(ARCH),arm64)
  CROSS_COMPILE ?= aarch64-linux-gnu-
  ifeq ($(origin CC),default)
    CC := $(CROSS_COMPILE)gcc
  endif
  ifeq ($(origin AR),default)
    AR := $(CROSS_COMPILE)ar
  endif
  ARCH_CFLAGS ?= -march=armv8-a
  BUILD := build/arm64
else
  $(error unsupported ARCH '$(ARCH)' (use native, arm32 or arm64))
endif

CFLAGS ?= -std=gnu11 -O2 -Wall -Wextra -ffp-contract=off

ifeq ($(SIMD),scalar)
  SIMD_KIND := scalar
else ifeq ($(SIMD),sse)
  SIMD_KIND := sse
else ifeq ($(SIMD),neon)
  SIMD_KIND := neon
else ifeq ($(SIMD),auto)
  ifeq ($(ARCH),arm32)
    SIMD_KIND := neon
  else ifeq ($(ARCH),arm64)
    SIMD_KIND := neon
  else
    UNAME_M := $(shell uname -m)
    ifneq ($(filter x86_64 amd64 i386 i486 i586 i686,$(UNAME_M)),)
      SIMD_KIND := sse
    else ifneq ($(filter aarch64 arm64 armv7l armv8l,$(UNAME_M)),)
      SIMD_KIND := neon
    else
      SIMD_KIND := scalar
    endif
  endif
else
  $(error unsupported SIMD '$(SIMD)' (use auto, scalar, sse or neon))
endif

ifeq ($(SIMD_KIND),sse)
  SIMD_CFLAGS := -DDP4_IO_SIMD_SSE -msse2
  SPEEX_SIMD_CFLAGS := -DUSE_SSE
else ifeq ($(SIMD_KIND),neon)
  SIMD_CFLAGS := -DDP4_IO_SIMD_NEON
  SPEEX_SIMD_CFLAGS := -DUSE_NEON
else
  SIMD_CFLAGS := -DDP4_IO_SIMD_SCALAR
  SPEEX_SIMD_CFLAGS :=
endif

ifeq ($(RESAMPLER),speex)
  RESAMPLER_DEFS := -DDP4_IO_RESAMPLER_USE_CUSTOM=0
  RESAMPLER_SRCS :=
else ifeq ($(RESAMPLER),custom)
  RESAMPLER_DEFS := -DDP4_IO_RESAMPLER_USE_CUSTOM=1
  RESAMPLER_SRCS := src/resample/resampler_custom.c
else
  $(error unsupported RESAMPLER '$(RESAMPLER)' (use speex or custom))
endif

# Keep each backend in its own tree so switching cannot reuse stale objects.
ifneq ($(RESAMPLER),speex)
  BUILD := $(BUILD)/$(RESAMPLER)
endif

SPEEX_DEFS := -DOUTSIDE_SPEEX -DRANDOM_PREFIX=dp4_io_speex \
              -DFLOATING_POINT -DRESAMPLE_FULL_SINC_TABLE

CPPFLAGS += -Iinclude -Isrc -Ithird_party/speexdsp
BASE_CFLAGS := $(CFLAGS) $(ARCH_CFLAGS) $(SIMD_CFLAGS) $(RESAMPLER_DEFS) \
               $(SPEEX_DEFS) -MMD -MP
SPEEX_CFLAGS := -std=gnu11 -O3 -Wall -Wextra -ffp-contract=off \
                $(ARCH_CFLAGS) $(SPEEX_SIMD_CFLAGS) $(SPEEX_DEFS) \
                -Ithird_party/speexdsp -MMD -MP

LIB := $(BUILD)/libdp4_io.a

LIB_SRCS := \
  src/analog/preemphasis.c \
  src/analog/deemphasis.c \
  src/analog/softclip.c \
  src/adc/adc.c \
  src/dac/dac.c \
  src/resample/resampler.c \
  src/$(BASE_PREFIX)_input.c \
  src/$(BASE_PREFIX)_output.c \
  src/internal/biquad.c

LIB_SRCS += $(RESAMPLER_SRCS)

LIB_OBJS := $(LIB_SRCS:%.c=$(BUILD)/obj/%.o)
SPEEX_OBJ := $(BUILD)/obj/third_party/speexdsp/resample.o

ifeq ($(RESAMPLER),speex)
LIB_ALL_OBJS := $(LIB_OBJS) $(SPEEX_OBJ)
else
LIB_ALL_OBJS := $(LIB_OBJS)
endif

TEST_NAMES := test_stages test_chain test_reset test_sanitize \
              test_filters test_max_out test_measure test_softclip test_gain \
              test_converters
TEST_BINS := $(addprefix $(BUILD)/tests/,$(TEST_NAMES))

DEMO := $(BUILD)/tools/dp4_io_demo
SWEEP := $(BUILD)/tools/dp4_io_sweep
BENCH := $(BUILD)/tools/dp4_io_bench
TOOL_BINS := $(DEMO) $(SWEEP) $(BENCH)

.PHONY: all lib tools tests test bench sweep demo clean

all: lib
ifeq ($(ARCH),native)
all: tools tests
endif

lib: $(LIB)

tools: $(TOOL_BINS)

tests: $(TEST_BINS)

$(LIB): $(LIB_ALL_OBJS)
	@mkdir -p $(dir $@)
	$(AR) rcs $@ $^

$(BUILD)/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(BASE_CFLAGS) $(CPPFLAGS) -c $< -o $@

$(SPEEX_OBJ): third_party/speexdsp/resample.c
	@mkdir -p $(dir $@)
	$(CC) $(SPEEX_CFLAGS) $(CPPFLAGS) -c $< -o $@

ifeq ($(ARCH),native)

$(BUILD)/tests/%: tests/%.c tests/test_util.h $(LIB)
	@mkdir -p $(dir $@)
	$(CC) $(BASE_CFLAGS) $(CPPFLAGS) -Itools $< -o $@ $(LIB) -lm

$(SWEEP): tools/$(BASE_PREFIX)_sweep.c tools/dsp_util.h $(LIB)
	@mkdir -p $(dir $@)
	$(CC) $(BASE_CFLAGS) $(CPPFLAGS) -Itools $< -o $@ $(LIB) -lm

$(BENCH): tools/$(BASE_PREFIX)_bench.c tools/dsp_util.h $(LIB)
	@mkdir -p $(dir $@)
	$(CC) $(BASE_CFLAGS) $(CPPFLAGS) -Itools $< -o $@ $(LIB) -lm

$(DEMO): tools/$(BASE_PREFIX)_demo.c src/wav.c src/wav.h $(LIB)
	@mkdir -p $(dir $@)
	$(CC) $(BASE_CFLAGS) $(CPPFLAGS) tools/$(BASE_PREFIX)_demo.c src/wav.c \
		-o $@ $(LIB) -lm -lsndfile

test: $(TEST_BINS)
	@for t in $(TEST_BINS); do \
		echo "RUN $$t"; \
		$$t || exit 1; \
	done

bench: $(BENCH)
	$(BENCH)

sweep: $(SWEEP)
	$(SWEEP)

demo: $(DEMO)

endif

clean:
	rm -rf build

-include $(LIB_OBJS:.o=.d) $(SPEEX_OBJ:.o=.d)
