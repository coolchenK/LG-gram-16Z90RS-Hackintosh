# Makefile — Builds IntelSOFDMIC.kext (v0.3.1 with RNNoise & native built-in mic localization), sofdmic-ctl, and ASan/UBSan tests.
# SPDX-License-Identifier: BSD-3-Clause

KEXT       := IntelSOFDMIC
BUNDLE_ID  := com.lggram.IntelSOFDMIC
VERSION    := $(shell cat VERSION)
SDK        ?= ./MacKernelSDK
MIN_OS     ?= 12.0
BUILD      := build
CONFIG     := $(if $(DEBUG),Debug,Release)
OUT        := $(BUILD)/$(CONFIG)/$(KEXT).kext
CLI        := $(BUILD)/$(CONFIG)/sofdmic-ctl
TESTBIN    := $(BUILD)/test_sof_dmic
TESTRNN    := $(BUILD)/test_rnnoise_dsp

CC         := xcrun clang
CXX        := xcrun clang++
SDKROOT    := $(shell xcrun --show-sdk-path 2>/dev/null)
RESDIR     := $(shell xcrun clang -print-resource-dir 2>/dev/null)
KMODCXX    := $(if $(wildcard $(SDKROOT)/usr/lib/libkmodc++.a),-lkmodc++,)
CCKEXT     := $(firstword $(wildcard $(RESDIR)/lib/darwin/libclang_rt.cc_kext.a) -lcc_kext)
ARCH       := -arch x86_64 -mmacosx-version-min=$(MIN_OS)

COMMON     := $(ARCH) -mkernel -nostdinc -fno-builtin -fno-common \
              -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT \
              -isystem $(SDK)/Headers -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations

# Pure-integer kernel-thread TUs: compiler-enforced ZERO SSE/FPU instructions!
NO_SSE     := -mno-sse -mno-sse2 -mno-mmx $(if $(DEBUG),-O0 -g -DDEBUG,-Os)
CXXFLAGS_INT := $(COMMON) $(NO_SSE) -std=gnu++17 -fapple-kext -fno-rtti -fno-exceptions
CFLAGS_INT   := $(COMMON) $(NO_SSE) -std=gnu11 \
                -DKEXT_BUNDLE_ID=$(BUNDLE_ID) -DKEXT_VERSION='"$(VERSION)"'

# Isolated SSE2/float TUs: ONLY called from IOAudioEngine::convertInputSamples() on coreaudiod thread!
FLOAT_OPT  := -msse2 -fno-fast-math -fno-math-errno $(if $(DEBUG),-O1 -g -DDEBUG,-O2)
CXXFLAGS_FLT := $(COMMON) $(FLOAT_OPT) -std=gnu++17 -fapple-kext -fno-rtti -fno-exceptions
CFLAGS_RNN   := $(COMMON) $(FLOAT_OPT) -std=gnu11 -w

LDFLAGS    := $(ARCH) -mkernel -nostdlib -Xlinker -kext -Xlinker -export_dynamic \
              $(SDK)/Library/x86_64/libkmod.a $(KMODCXX) $(CCKEXT)

OBJ        := $(BUILD)/$(CONFIG)/obj
OBJ_RNN    := $(OBJ)/rnnoise
INT_CPP    := kext/IntelSOFDMIC.cpp kext/IntelSOFDMICUserClient.cpp
FLT_CPP    := kext/IntelSOFDMIC_FloatDSP.cpp
SRCS_C     := kext/kmod_info.c
RNN_C      := kext/rnnoise/denoise.c kext/rnnoise/rnn.c kext/rnnoise/rnn_data.c \
              kext/rnnoise/pitch.c kext/rnnoise/celt_lpc.c kext/rnnoise/kiss_fft.c

OBJS_INT   := $(INT_CPP:kext/%.cpp=$(OBJ)/%.o) $(SRCS_C:kext/%.c=$(OBJ)/%.o)
OBJS_FLT   := $(FLT_CPP:kext/%.cpp=$(OBJ)/%.o) $(RNN_C:kext/rnnoise/%.c=$(OBJ_RNN)/%.o)
OBJS       := $(OBJS_INT) $(OBJS_FLT)

HDRS       := kext/sof_regs.hpp kext/sof_dsp.hpp kext/SharedIoctl.hpp kext/IntelSOFDMIC.hpp
HDRS_FLT   := $(HDRS) kext/sof_rnnoise_dsp.hpp kext/rnnoise/rnnoise_kern.h

.PHONY: all kext cli test clean
all: kext cli

kext: $(OUT)
cli: $(CLI)

$(OBJ)/IntelSOFDMIC_FloatDSP.o: kext/IntelSOFDMIC_FloatDSP.cpp $(HDRS_FLT) | $(OBJ)
	$(CXX) $(CXXFLAGS_FLT) -c $< -o $@

$(OBJ_RNN)/%.o: kext/rnnoise/%.c | $(OBJ_RNN)
	$(CC) $(CFLAGS_RNN) -c $< -o $@

$(OBJ)/%.o: kext/%.cpp $(HDRS) | $(OBJ)
	$(CXX) $(CXXFLAGS_INT) -c $< -o $@

$(OBJ)/%.o: kext/%.c | $(OBJ)
	$(CC) $(CFLAGS_INT) -c $< -o $@

$(OBJ):
	mkdir -p $@

$(OBJ_RNN):
	mkdir -p $@

$(OUT): $(OBJS) kext/Info.plist
	rm -rf $@ && mkdir -p $@/Contents/MacOS
	$(CXX) $(OBJS) $(LDFLAGS) -o $@/Contents/MacOS/$(KEXT)
	$(if $(DEBUG),,strip -x $@/Contents/MacOS/$(KEXT))
	sed 's/__VERSION__/$(VERSION)/g' kext/Info.plist > $@/Contents/Info.plist
	@echo "Built $@ ($(VERSION))"

$(CLI): tools/sofdmic_ctl.cpp $(HDRS) | $(OBJ)
	$(CXX) -arch x86_64 -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter \
		tools/sofdmic_ctl.cpp -framework IOKit -framework CoreFoundation -lm -o $@
	@echo "Built $@"

test: tests/test_sof_dmic.cpp tests/test_rnnoise_dsp.cpp kext/sof_regs.hpp kext/sof_dsp.hpp kext/sof_rnnoise_dsp.hpp $(RNN_C)
	mkdir -p $(BUILD)/test_rnn_obj
	$(CXX) -std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra \
		tests/test_sof_dmic.cpp -lm -o $(TESTBIN)
	$(TESTBIN) $(FW) $(NHLT)
	for f in $(RNN_C); do \
		b=$$(basename $$f .c); \
		$(CC) -std=gnu11 -O1 -g -fsanitize=address,undefined -fno-fast-math -fno-math-errno -w \
			-c $$f -o $(BUILD)/test_rnn_obj/$$b.o; \
	done
	$(CXX) -std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra \
		-c tests/test_rnnoise_dsp.cpp -o $(BUILD)/test_rnn_obj/test_rnnoise_dsp.o
	$(CXX) -fsanitize=address,undefined $(BUILD)/test_rnn_obj/*.o -lm -o $(TESTRNN)
	$(TESTRNN) $(WAV)

clean:
	rm -rf $(BUILD)
