# SDL2 files test program (ticket 039), written for this project. Built as tests/switch/sdlrender is: from libnx's
# application template, linked with devkitPro's SDL2 portlib: sdl2.pc's libraries (switch-sdl2 2.28.5) plus -lm, which
# Mesa's nv50 code needs for exp2f and log2f. Only the program's own code (main.o) is ever translated; SDL2, EGL, Mesa,
# libdrm_nouveau, libstdc++ and libnx stay untranslated (docs/translator.md, "SDL2 files and images (039)"). Built in the
# lanes by tests/switch-host/xlat_sdlfiles/generate.sh: nothing built here is committed. Its files (romfs:/) come from
# assets.py; they are not in the ELF, so this Makefile does not need them.
.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error DEVKITPRO is not set; build with tests/switch-host/xlat_sdlfiles/generate.sh)
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

TARGET     := sdlfiles
BUILD      := build
SOURCES    := source
APP_TITLE  := SDL2 files test
APP_AUTHOR := ps3-homebrew

# -fno-tree-vectorize, as 026 first built Switch Breakout: GCC scales an SDL_Rect's w and h with ADD and SHL (vector, 2S),
# which the translator does not support.
ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS   := -g -Wall -O2 -fno-tree-vectorize -ffunction-sections $(ARCH) $(INCLUDE) -D__SWITCH__ -D_REENTRANT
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
export OFILES   := $(foreach dir,$(SOURCES),$(patsubst %.c,%.o,$(notdir $(wildcard $(dir)/*.c))))
export INCLUDE  := $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(PORTLIBS)/include/SDL2 -I$(CURDIR)/$(BUILD)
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
