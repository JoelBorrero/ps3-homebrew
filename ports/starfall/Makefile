# Builds the patched Starfall for the Switch (ticket 040), written for this project. generate.sh
# (tests/switch-host/xlat_starfall) copies it into the patched copy of third_party/starfall and runs it there: nothing
# built with it is committed. Made as tests/switch/sdlrender's: from libnx's application template, linked with
# devkitPro's SDL2 portlib: sdl2.pc's libraries (switch-sdl2 2.28.5) plus -lm, which Mesa's nv50 code and the game's
# sine need. Only the game's own code is ever translated (docs/translator.md, "SDL2 by symbol (034)").
#   make                       the released game: no developer tools, as upstream's "make release"
#   make STARFALL_DEV_TOOLS=1  upstream's developer tools too (the boss test, xlat_starfall_boss); not for release
.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error DEVKITPRO is not set; build with tests/switch-host/xlat_starfall/generate.sh)
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

TARGET     := starfall
BUILD      := build
SOURCES    := . src
APP_TITLE  := Starfall
APP_AUTHOR := ps3-homebrew

ifeq ($(strip $(STARFALL_DEV_TOOLS)),1)
DEVFLAGS := -DSTARFALL_DEV_TOOLS
else
NOT_BUILT := src/dev_tools.c
endif

# -fno-tree-vectorize: see ports/starfall/README.md.
ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS   := -g -Wall -O2 -fno-tree-vectorize -ffunction-sections $(ARCH) $(DEVFLAGS) $(INCLUDE) \
	    -D__SWITCH__ -D_REENTRANT
ASFLAGS  := -g $(ARCH)
LDFLAGS   = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
# sdl2.pc's Libs (switch-sdl2 2.28.5-4), then -lm.
LIBS     := -lSDL2 -lEGL -lstdc++ -lglapi -ldrm_nouveau -lnx -lpthread -lm
LIBDIRS  := $(PORTLIBS) $(LIBNX)

ifneq ($(BUILD),$(notdir $(CURDIR)))
# Top level: run make again inside $(BUILD).

export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)
export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR  := $(CURDIR)/$(BUILD)
export LD       := $(CC)
export OFILES   := $(patsubst %.c,%.o,$(notdir $(filter-out $(NOT_BUILT),$(sort $(foreach dir,$(SOURCES),$(wildcard $(dir)/*.c))))))
export INCLUDE  := -I$(CURDIR)/include $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(PORTLIBS)/include/SDL2 \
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
