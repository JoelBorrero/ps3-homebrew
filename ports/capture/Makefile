# Builds the patched Capture the Flag for the Switch (ticket 053), written for this project. The generate.sh of
# tests/switch-host/xlat_capture and xlat_capture_replays copy it into the patched copy of third_party/capture and run it
# there: nothing built with it is committed. Made as ports/starfall/Makefile. The headers that tools/build_sprites.py
# writes to platform/common must be there first.
#   make                     the game, capture.elf: the port's main.c and upstream's rules and scene
#   make CAPTURE_REPLAYS=1   the replay test, replays.elf: replays.c and upstream's rules, without SDL
.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error DEVKITPRO is not set; build with tests/switch-host/xlat_capture/generate.sh)
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

BUILD      := build
SOURCES    := . core platform/common
APP_TITLE  := Capture the Flag
APP_AUTHOR := ps3-homebrew

ifeq ($(strip $(CAPTURE_REPLAYS)),1)
TARGET     := replays
NOT_BUILT  := ./main.c platform/common/scene.c platform/common/audio_names.c
SDL_LIBS   :=
else
TARGET     := capture
NOT_BUILT  := ./replays.c core/selftest.c
SDL_LIBS   := -lSDL2 -lEGL -lstdc++ -lglapi -ldrm_nouveau
endif

# -fno-tree-vectorize: see ports/capture/README.md.
ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS   := -g -std=gnu23 -Wall -O2 -fno-tree-vectorize -ffunction-sections $(ARCH) $(INCLUDE) \
	    -D__SWITCH__ -D_REENTRANT
ASFLAGS  := -g $(ARCH)
LDFLAGS   = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
# sdl2.pc's Libs (switch-sdl2 2.28.5-4), then -lm.
LIBS     := $(SDL_LIBS) -lnx -lpthread -lm
LIBDIRS  := $(PORTLIBS) $(LIBNX)

ifneq ($(BUILD),$(notdir $(CURDIR)))
# Top level: run make again inside $(BUILD).

export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)
export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR  := $(CURDIR)/$(BUILD)
export LD       := $(CC)
export OFILES   := $(patsubst %.c,%.o,$(notdir $(filter-out $(NOT_BUILT),$(sort $(foreach dir,$(SOURCES),$(wildcard $(dir)/*.c))))))
export INCLUDE  := -I$(CURDIR)/core -I$(CURDIR)/platform/common $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(PORTLIBS)/include/SDL2 \
		-I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: $(BUILD) clean all

all: $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).elf

else
# Inside $(BUILD): compile and link (the ELF is all the translator needs).
.PHONY: all

all: $(OUTPUT).elf

$(OUTPUT).elf: $(OFILES)

-include $(OFILES:.o=.d)

endif
