#---------------------------------------------------------------------------------
# Hyper-Front-nx -- Native deko3d Nintendo Switch Port of Hyper Front Offline
# Author: Bánh Mì | Version: 1.0
# Output: sdmc:/switch/Hyper-Front-nx/Hyper-Front-nx.nro
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITPRO)),)
$(error "Set DEVKITPRO in your environment. (export DEVKITPRO=/opt/devkitpro)")
endif
include $(DEVKITPRO)/libnx/switch_rules

TARGET      := Hyper-Front-nx
APP_TITLE   := Hyper Front Offline
APP_AUTHOR  := Bánh Mì
APP_VERSION := 1.0
APP_ICON    := ../../resources/icon_256.jpg
export APP_TITLE APP_AUTHOR APP_VERSION APP_ICON

PGO     ?= off
PGO_DIR ?= pgo_data
ifndef PGO_ROOT
PGO_ROOT := $(CURDIR)
endif
ifndef PGO_ABS_DIR
PGO_ABS_DIR := $(abspath $(PGO_DIR))
endif
export PGO PGO_DIR PGO_ROOT PGO_ABS_DIR

ifeq ($(PGO),gen)
BUILD       := temp/build-deko3d-pgo-gen
PGO_WIN_BLD := $(shell cygpath -w '$(PGO_ROOT)/$(BUILD)')
PGO_CFLAGS  := -fprofile-generate -fprofile-dir=sdmc:/switch/Hyper-Front-nx/pgo -fprofile-prefix-path='$(PGO_WIN_BLD)' -fprofile-update=prefer-atomic -DHF_PGO_GEN=1
PGO_LDFLAGS := -fprofile-generate -Wl,--wrap=fopen
else ifeq ($(PGO),use)
BUILD       := temp/build-deko3d-pgo-use
PGO_WIN_BLD := $(shell cygpath -w '$(PGO_ROOT)/$(BUILD)')
PGO_WIN_DIR := $(shell cygpath -w '$(PGO_ABS_DIR)')
PGO_CFLAGS  := -fprofile-use -fprofile-dir='$(PGO_WIN_DIR)' -fprofile-prefix-path='$(PGO_WIN_BLD)' -fprofile-correction -Wno-missing-profile -Wno-error=coverage-mismatch
PGO_LDFLAGS := -fprofile-use
else
BUILD       := temp/build-deko3d
PGO_CFLAGS  :=
PGO_LDFLAGS :=
endif
SOURCES  := source source/dkgles3
INCLUDES := source source/dkgles3

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

CFLAGS   := -g -Wall -O3 -fno-omit-frame-pointer -ffunction-sections -fdata-sections $(ARCH) \
            -DHF_BACKEND_DEKO3D=1 -DCRASH_BT_DEPTH=24 \
            $(INCLUDE) -D__SWITCH__ $(PGO_CFLAGS)
CXXFLAGS := $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++17
ASFLAGS  := -g $(ARCH)

LDFLAGS   = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,--gc-sections -Wl,-Map,$(notdir $*.map) \
            -Wl,--wrap=diagAbortWithResult -Wl,--wrap=svcBreak -Wl,--wrap=abort -Wl,--wrap=__assert_func -Wl,--wrap=_exit $(PGO_LDFLAGS)

# 100% Native deko3d + switch-ffmpeg (MP4 video) — ZERO Mesa, ZERO Gallium, ZERO Nouveau, ZERO Vulkan!
LIBS := -ldeko3d -lavformat -lavcodec -lswscale -lswresample -lavutil -ldav1d -lbz2 -lpng -lz -lnx -lm -lstdc++
LIBDIRS := $(PORTLIBS) $(LIBNX)

ifneq ($(IN_BUILD),1)
export IN_BUILD := 1
export OUTPUT   := ../../temp/$(TARGET)
export VPATH    := $(foreach dir,$(SOURCES),../../$(dir))
export DEPSDIR  := .

CFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))

export LD := $(CXX)
export OFILES   := $(SFILES:.s=.o) $(CPPFILES:.cpp=.o) $(CFILES:.c=.o)
export INCLUDE  := $(foreach dir,$(INCLUDES),-I../../$(dir)) \
                   -I$(PORTLIBS)/include -I$(LIBNX)/include -I.
export LIBPATHS := -L$(PORTLIBS)/lib -L$(LIBNX)/lib

.PHONY: all clean
all: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f ../../Makefile
	@mkdir -p switch/Hyper-Front-nx/logs
	@cp -f temp/$(TARGET).nro switch/Hyper-Front-nx/$(TARGET).nro
	@echo "staged ... switch/Hyper-Front-nx/$(TARGET).nro"
$(BUILD):
	@mkdir -p $@
clean:
	@rm -fr $(BUILD) temp/$(TARGET).nro temp/$(TARGET).nacp temp/$(TARGET).elf switch/Hyper-Front-nx/$(TARGET).nro
else
DEPENDS := $(OFILES:.o=.d)
NROFLAGS := --icon=$(APP_ICON) --nacp=$(OUTPUT).nacp
all : $(OUTPUT).nro
$(OUTPUT).nacp: ../../Makefile
	@nacptool --create "$(APP_TITLE)" "$(APP_AUTHOR)" "$(APP_VERSION)" $@ $(NACPFLAGS)
	@for i in 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do printf 'B\xc3\xa1nh M\xc3\xac\0\0\0\0' | dd of=$@ bs=1 seek=$$((i*768+512)) conv=notrunc 2>/dev/null; done
	@echo built ... $(notdir $@)
$(OUTPUT).nro : $(OUTPUT).elf $(OUTPUT).nacp
$(OUTPUT).elf : $(OFILES)
-include $(DEPENDS)
endif
