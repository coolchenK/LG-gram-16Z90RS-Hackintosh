# Makefile — Builds LGGramFan.kext, ASan/UBSan host unit tests, and binary audit.
# SPDX-License-Identifier: BSD-3-Clause

KEXT         := LGGramFan
BUNDLE_ID    := com.lggram.LGGramFan
VERSION      := 0.3.0
SDK          ?= ./MacKernelSDK
LILU         ?= ./Lilu.kext
KEXT_REF_DIR ?= ../../EFI/OC/Kexts
VSMC_KEXT    ?= $(KEXT_REF_DIR)/VirtualSMC.kext
LILU_KEXT    ?= $(KEXT_REF_DIR)/Lilu.kext
REF_KEXT     ?= $(KEXT_REF_DIR)/SMCBatteryManager.kext
KDK_EXT      ?= /Library/Developer/KDKs/KDK_current/System/Library/Extensions
MIN_OS       ?= 12.0
BUILD        := build
OUT          := $(BUILD)/$(KEXT).kext
BIN          := $(OUT)/Contents/MacOS/$(KEXT)
OBJ          := $(BUILD)/obj
TESTBIN      := $(BUILD)/test_lggramfan

CC           := xcrun clang
CXX          := xcrun clang++
RESDIR       := $(shell xcrun clang -print-resource-dir 2>/dev/null)
CCKEXT       := $(firstword $(wildcard $(RESDIR)/lib/darwin/libclang_rt.cc_kext.a) -lcc_kext)
ARCH         := -arch x86_64 -mmacosx-version-min=$(MIN_OS)

# Strict zero-SSE, pure-integer kernel compilation flags
COMMON       := $(ARCH) -mkernel -nostdinc -fno-builtin -fno-common -mno-red-zone \
                -mno-sse -mno-sse2 -mno-mmx \
                -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT \
                -DPRODUCT_NAME=$(KEXT) -DMODULE_VERSION=$(VERSION) \
                -isystem $(SDK)/Headers \
                -isystem $(LILU)/Contents/Resources \
                -isystem $(CURDIR) \
                -Wall -Wextra -Werror

CXXFLAGS     := $(COMMON) $(if $(DEBUG),-O0 -g -DDEBUG,-Os) \
                -std=gnu++17 -fapple-kext -fno-rtti -fno-exceptions
CFLAGS       := $(COMMON) $(if $(DEBUG),-O0 -g -DDEBUG,-Os) \
                -std=gnu11 -DKEXT_BUNDLE_ID=$(BUNDLE_ID) -DKEXT_VERSION='"$(VERSION)"'

LDFLAGS      := $(ARCH) -mkernel -nostdlib -Xlinker -kext -Xlinker -export_dynamic \
                $(SDK)/Library/x86_64/libkmod.a $(CCKEXT)

SRCS_CPP     := kext/LGGramFan.cpp kext/LGGramFanUserClient.cpp
SRCS_C       := kext/kmod_info.c
HDRS         := common/LGGramFanShared.hpp kext/LGGramFanLogic.hpp kext/LGGramFan.hpp
OBJS         := $(SRCS_CPP:kext/%.cpp=$(OBJ)/%.o) $(SRCS_C:kext/%.c=$(OBJ)/%.o)

.PHONY: all kext tools test test-tools audit clean

all: kext tools

kext: $(OUT)

tools:
	$(MAKE) -f tools/Makefile.tools all

$(OBJ):
	mkdir -p $@

$(OBJ)/%.o: kext/%.cpp $(HDRS) | $(OBJ)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJ)/%.o: kext/%.c | $(OBJ)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT): $(OBJS) kext/Info.plist
	rm -rf $@ && mkdir -p $@/Contents/MacOS
	$(CXX) $(OBJS) $(LDFLAGS) -o $(BIN)
	$(if $(DEBUG),,strip -x $(BIN))
	cp kext/Info.plist $@/Contents/Info.plist
	@echo "Built $@ ($(VERSION))"

test: tests/test_lggramfan.cpp common/LGGramFanShared.hpp kext/LGGramFanLogic.hpp
	mkdir -p $(BUILD)
	$(CXX) -std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Werror \
		tests/test_lggramfan.cpp -o $(TESTBIN)
	$(TESTBIN)

test-tools:
	$(MAKE) -f tools/Makefile.tools test

audit: $(OUT) tests/audit_kext.py
	python3 tests/audit_kext.py $(OUT) $(KDK_EXT) $(LILU_KEXT) $(VSMC_KEXT) $(REF_KEXT)

clean:
	rm -rf $(BUILD)
