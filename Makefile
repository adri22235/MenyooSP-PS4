# Menyoosp PS4 GoldHEN PRX Makefile (OpenOrbis + LLVM 18 + C++17 STL)

ifndef OO_PS4_TOOLCHAIN
$(error OO_PS4_TOOLCHAIN is not set! Export OO_PS4_TOOLCHAIN to your OpenOrbis PS4Toolchain path.)
endif

GOLDHEN_SDK ?= $(firstword $(wildcard ../GoldHEN_Plugins_SDK $(HOME)/ps4/GoldHEN_Plugins_SDK /opt/GoldHEN_Plugins_SDK))
DEBUG_LOG ?= 0
TARGET := menyoosp_ps4.prx
OUT_DIR ?= bin
ODIR := build
FINAL := $(OUT_DIR)/$(TARGET)
ELF_FINAL := $(ODIR)/menyoosp_ps4.elf

CC := clang
CXX := clang++
LD := ld.lld
OBJCOPY := llvm-objcopy

# Discover all synced upstream C++ sources + overrides + pugixml + PS4 bridge
UPSTREAM_CPPS := $(shell find menyoosp_src -name '*.cpp' | sort)
OVERRIDE_CPPS := $(shell find source/ps4_overrides -name '*.cpp' | sort)
PS4_CPPS := source/ps4_libcxx_shim.cpp source/ps4_native_map.cpp source/ps4_scripthookv.cpp external/pugixml/src/pugixml.cpp
ALL_CPPS := $(PS4_CPPS) $(OVERRIDE_CPPS) $(UPSTREAM_CPPS)
C_SRCS := source/ps4_entry.c external/simpleini/ConvertUTF.c

OBJS := $(patsubst %.c,$(ODIR)/%.o,$(C_SRCS)) $(patsubst %.cpp,$(ODIR)/%.o,$(ALL_CPPS))

COMMON_INCS := \
	-Icompat \
	-Iinclude \
	-Imenyoosp_src \
	-Imenyoosp_src/Memory \
	-Imenyoosp_src/Menu \
	-Imenyoosp_src/Misc \
	-Imenyoosp_src/Natives \
	-Imenyoosp_src/Scripting \
	-Imenyoosp_src/Submenus \
	-Imenyoosp_src/Submenus/Spooner \
	-Imenyoosp_src/Submenus/Teleport \
	-Imenyoosp_src/Util \
	-Iexternal \
	-Iexternal/pugixml/src \
	-Iexternal/simpleini \
	-Iexternal/json/single_include \
	-I$(GOLDHEN_SDK)/include

DEBUG_FLAGS :=
ifeq ($(DEBUG_LOG),1)
	DEBUG_FLAGS := -DMENYOOSP_DEBUG_LOG=1
endif

CFLAGS := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -fno-stack-protector -O2 -Wall $(COMMON_INCS) -isystem "$(OO_PS4_TOOLCHAIN)/include" -D__PS4__=1 $(DEBUG_FLAGS)

CXXFLAGS := --target=x86_64-pc-freebsd12-elf -std=gnu++17 -nostdinc++ -fPIC -funwind-tables -fno-stack-protector -fexceptions -O2 \
	-Wno-deprecated-declarations -Wno-unused-value -Wno-reorder -Wno-switch -Wno-unknown-pragmas \
	-Wno-writable-strings -Wno-sign-compare -Wno-ignored-attributes -Wno-nonnull \
	-isystem "$(OO_PS4_TOOLCHAIN)/include/c++/v1" -isystem "$(OO_PS4_TOOLCHAIN)/include" \
	-include include/ps4_win_compat.h $(COMMON_INCS) -D__PS4__=1 -DNDEBUG $(DEBUG_FLAGS)

LFLAGS := -m elf_x86_64 -pie --script link_prx.x -e _init -Bsymbolic --eh-frame-hdr \
	-L"$(OO_PS4_TOOLCHAIN)/lib" -L"$(GOLDHEN_SDK)" -L"$(GOLDHEN_SDK)/build"

CRT_PRX := $(firstword $(wildcard $(GOLDHEN_SDK)/crt/crtprx.o $(GOLDHEN_SDK)/build/crtprx.o $(GOLDHEN_SDK)/crtprx.o))
LIBS := -lc++ -lc++abi -lSceLibcInternal -lGoldHEN_Hook -lkernel -lSceSysmodule

UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Linux)
	CREATE_FSELF := $(OO_PS4_TOOLCHAIN)/bin/linux/create-fself
else
	CREATE_FSELF := $(OO_PS4_TOOLCHAIN)/bin/macos/create-fself
endif

.PHONY: all clean sync natives

all: $(FINAL)

sync:
	python3 tools/sync_upstream.py

natives:
	python3 tools/gen_natives_map.py

$(FINAL): $(ELF_FINAL)
	@mkdir -p $(dir $@)
	$(CREATE_FSELF) -in=$< -out=$(ODIR)/$(TARGET).oelf --lib=$@ --paid 0x3800000000000011

$(ELF_FINAL): $(OBJS)
	@mkdir -p $(dir $@)
	$(LD) "$(CRT_PRX)" $(OBJS) -o $@ $(LFLAGS) $(LIBS)

$(ODIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(ODIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -rf $(ODIR) $(FINAL) $(TARGET)
