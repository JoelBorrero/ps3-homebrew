# SDL2 render test, built with PSL1GHT (source tools/ps3dev-env.sh first) and devkitPro (ticket 034; docs/sdlrender.md).
#   make            sdlrender.self (compiles the Cg shaders of apps/sprites/shaders with the SDK's cgcomp)
#   make pkg        sdlrender.pkg and sdlrender.gnpdrm.pkg
#   make clean
# Another Makefile can include this one (tests/switch-ps3-emulator/sdlrender_frames does): sources are found from
# this file's own folder, and the target is named after the folder make runs in.
# SDLRENDER_PROGRAM=<name> (environment or make argument) picks the Switch program: sdlrender (034, the default),
# sdlview (035), sdlsurface (036), sdlinput (037), sdlaudio (038), sdlfiles (039), sdlsave (041),
# sdlcolours (042) or sdlwindow (048). Each has its own title, APPID and CONTENTID, so all the packages can be installed. sdlfiles also has files,
# made by its assets.py: they go to romfs/ next to the .self and to USRDIR/romfs in the package. What a program saves
# goes to save/ next to the .self (USRDIR/save once installed): the program makes it when it saves, and make clean leaves it. starfall (040) is a game,
# third_party/starfall with ports/starfall's patch and Makefile, and has its own folder, apps/starfall, which includes this
# file (docs/starfall.md). So is capture (053), Capture the Flag: third_party/capture with ports/capture, in apps/capture
# (docs/capture.md). Its files are made by its generate.sh, and go where sdlfiles's do. And hydra (060), Hydra Harmonics:
# third_party/hydra with ports/hydra and ports/libdragon, in apps/hydra (docs/hydra.md). And fjordrally (062), Fjordrally:
# third_party/fjordrally with ports/fjordrally, in apps/fjordrally (docs/fjordrally.md). And mallard (063), Mallard:
# third_party/mallard with ports/mallard and ports/libdragon, in apps/mallard (docs/mallard.md).
# First runs tests/switch-host/xlat_<name>/generate.sh, which builds tests/switch/<name> with devkitA64 and devkitPro's
# SDL2 portlib in the build folder and translates it into $(CURDIR)/build/gen/<name>.c: always in the folder make
# runs in, never next to the sources, and never committed (it carries library data and build paths). Then builds
# source/ (guest.c includes the runtime and the generated C), the portable engine (engine/src), the shared PS3 video
# module (engine/ps3), and Switch Breakout's frame upload, apps/breakout/source/frame.c, by its name (apps/breakout's
# main.c and guest.c are not built), with -std=c11, which
# translator/runtime/guest.h needs. Needs devkitPro at $(DEVKITPRO) (default /opt/devkitpro: the devkitpro-opt volume
# mounted there, next to ps3dev-opt at /opt) and stops with a message naming the volume when it is missing.
# SDLRENDER_TEST_FRAMES=<n> (environment or make argument; 120, the frames the program draws) builds the test
# program: it prints the frame hashes, the sound hashes (sdlaudio) and the "frames <n>" line the switch-host test prints.
# For starfall it is 780, what its script plays, for capture 889, for hydra 900, for fjordrally 785, for mallard 420, for sdlcolours 400 and for sdlwindow 90. Those seven also print an error line at exit when
# fewer frames than expected were scaled by the RSX (042).
# SDLRENDER_KEEP_SHAPE=1 shows a window that is not 16:9 in its own shape with black bars, not stretched (048).
# None of SDLRENDER_PROGRAM, SDLRENDER_TEST_FRAMES and SDLRENDER_KEEP_SHAPE is a dependency of the objects: run make clean before switching
# the program, or between a normal and a test build, in the same folder.
#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

# This file's own folder, taken before ppu_rules is included (which changes MAKEFILE_LIST).
SDLRENDER_DIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
SDLRENDER_REPO := $(abspath $(SDLRENDER_DIR)/../..)
# Switch Breakout's frame upload, shared by file name (vpath below), never by folder.
BREAKOUT_SRC := $(SDLRENDER_REPO)/apps/breakout/source
SHARED_CFILES := frame.c
include $(PSL1GHT)/ppu_rules

DEVKITPRO ?= /opt/devkitpro
export DEVKITPRO

# The Switch program to translate and run.
SDLRENDER_PROGRAM ?= sdlrender
ifeq ($(strip $(SDLRENDER_PROGRAM)),sdlrender)
TITLE		:=	SDL2 render test
APPID		:=	HSDL00034
else ifeq ($(strip $(SDLRENDER_PROGRAM)),sdlview)
TITLE		:=	SDL2 view test
APPID		:=	HSDL00035
else ifeq ($(strip $(SDLRENDER_PROGRAM)),sdlsurface)
TITLE		:=	SDL2 surface test
APPID		:=	HSDL00036
else ifeq ($(strip $(SDLRENDER_PROGRAM)),sdlinput)
TITLE		:=	SDL2 input test
APPID		:=	HSDL00037
else ifeq ($(strip $(SDLRENDER_PROGRAM)),sdlaudio)
TITLE		:=	SDL2 audio test
APPID		:=	HSDL00038
else ifeq ($(strip $(SDLRENDER_PROGRAM)),sdlfiles)
TITLE		:=	SDL2 files test
APPID		:=	HSDL00039
else ifeq ($(strip $(SDLRENDER_PROGRAM)),sdlsave)
TITLE		:=	SDL2 save test
APPID		:=	HSDL00041
else ifeq ($(strip $(SDLRENDER_PROGRAM)),sdlcolours)
TITLE		:=	SDL2 colour test
APPID		:=	HSDL00042
SCRIPTFLAGS	:=	-DSDLRENDER_COLOURS
else ifeq ($(strip $(SDLRENDER_PROGRAM)),sdlwindow)
TITLE		:=	SDL2 window test
APPID		:=	HSDL00048
SCRIPTFLAGS	:=	-DSDLRENDER_WINDOW
else ifeq ($(strip $(SDLRENDER_PROGRAM)),starfall)
TITLE		:=	Starfall
APPID		:=	HSTF00040
SCRIPTFLAGS	:=	-DSDLRENDER_STARFALL
else ifeq ($(strip $(SDLRENDER_PROGRAM)),capture)
TITLE		:=	Capture the Flag
APPID		:=	HCTF00053
SCRIPTFLAGS	:=	-DSDLRENDER_CAPTURE
else ifeq ($(strip $(SDLRENDER_PROGRAM)),hydra)
TITLE		:=	Hydra Harmonics
APPID		:=	HHYD00060
SCRIPTFLAGS	:=	-DSDLRENDER_HYDRA
ICON0		:=	$(SDLRENDER_REPO)/ports/hydra/ICON0.PNG
else ifeq ($(strip $(SDLRENDER_PROGRAM)),fjordrally)
TITLE		:=	Fjordrally
APPID		:=	HFJR00062
SCRIPTFLAGS	:=	-DSDLRENDER_FJORDRALLY
else ifeq ($(strip $(SDLRENDER_PROGRAM)),mallard)
TITLE		:=	Mallard
APPID		:=	HMAL00063
SCRIPTFLAGS	:=	-DSDLRENDER_MALLARD
ICON0		:=	$(SDLRENDER_REPO)/ports/mallard/ICON0.PNG
else
$(error "SDLRENDER_PROGRAM must be sdlrender, sdlview, sdlsurface, sdlinput, sdlaudio, sdlfiles, sdlsave, sdlcolours, sdlwindow, starfall, capture, hydra, fjordrally or mallard, not '$(SDLRENDER_PROGRAM)'")
endif
CONTENTID	:=	UP0001-$(APPID)_00-0000000000000000
PROGRAM		:=	$(strip $(SDLRENDER_PROGRAM))

# What the translated program is made from, besides the translator and its generate.sh.
ifeq ($(PROGRAM),starfall)
STARFALL_SRC	:=	$(SDLRENDER_REPO)/third_party/starfall
PROGRAM_SRC	:=	$(wildcard $(STARFALL_SRC)/*.c $(STARFALL_SRC)/src/* $(STARFALL_SRC)/include/*) \
			$(SDLRENDER_REPO)/ports/starfall/starfall.patch $(SDLRENDER_REPO)/ports/starfall/Makefile
else ifeq ($(PROGRAM),capture)
CAPTURE_SRC	:=	$(SDLRENDER_REPO)/third_party/capture
CAPTURE_PORT	:=	$(SDLRENDER_REPO)/ports/capture
PROGRAM_SRC	:=	$(wildcard $(CAPTURE_SRC)/core/* $(CAPTURE_SRC)/platform/common/* $(CAPTURE_SRC)/tools/*) \
			$(shell find $(CAPTURE_SRC)/new-assets -type f | sed 's/ /\\ /g') \
			$(CAPTURE_PORT)/capture.patch $(CAPTURE_PORT)/main.c $(CAPTURE_PORT)/adpcm.h $(CAPTURE_PORT)/Makefile
else ifeq ($(PROGRAM),hydra)
HYDRA_SRC	:=	$(SDLRENDER_REPO)/third_party/hydra
HYDRA_PORT	:=	$(SDLRENDER_REPO)/ports/hydra
PROGRAM_SRC	:=	$(wildcard $(HYDRA_SRC)/code/hydraharmonics/* $(HYDRA_SRC)/assets/hydraharmonics/* $(HYDRA_PORT)/*.c $(HYDRA_PORT)/*.h) \
			$(wildcard $(SDLRENDER_REPO)/ports/libdragon/*.c $(SDLRENDER_REPO)/ports/libdragon/*.h) \
			$(HYDRA_PORT)/hydra.patch $(HYDRA_PORT)/Makefile
else ifeq ($(PROGRAM),fjordrally)
FJORDRALLY_PORT	:=	$(SDLRENDER_REPO)/ports/fjordrally
PROGRAM_SRC	:=	$(wildcard $(SDLRENDER_REPO)/third_party/fjordrally/*.[ch] $(FJORDRALLY_PORT)/*.h) \
			$(FJORDRALLY_PORT)/fjordrally.patch $(FJORDRALLY_PORT)/source.sh $(FJORDRALLY_PORT)/Makefile
else ifeq ($(PROGRAM),mallard)
MALLARD_SRC	:=	$(SDLRENDER_REPO)/third_party/mallard
MALLARD_PORT	:=	$(SDLRENDER_REPO)/ports/mallard
PROGRAM_SRC	:=	$(wildcard $(MALLARD_SRC)/code/mallard/game/* $(MALLARD_PORT)/*.c $(MALLARD_PORT)/*.h) \
			$(wildcard $(SDLRENDER_REPO)/ports/libdragon/*.c $(SDLRENDER_REPO)/ports/libdragon/*.h) \
			$(MALLARD_PORT)/mallard.patch $(MALLARD_PORT)/Makefile
else
PROGRAM_SRC	:=	$(wildcard $(SDLRENDER_REPO)/tests/switch/$(PROGRAM)/source/*) \
			$(SDLRENDER_REPO)/tests/switch/$(PROGRAM)/Makefile
endif

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# SHADERS is a list of directories containing Cg shaders (.vcg vertex, .fcg fragment)
# INCLUDES is a list of directories containing extra header files
#---------------------------------------------------------------------------------
TARGET		:=	$(notdir $(CURDIR))
BUILD		:=	build
# GEN is where generate.sh writes $(PROGRAM).c (and its build of the Switch program): under the folder make runs in.
# translator/runtime, GEN, apps/breakout/source (frame.h) and, for the test build, tests/switch-host's
# xlat_sdlrender (frames.h), xlat_sdlinput (input.h), xlat_sdlaudio (audio.h), xlat_starfall, xlat_capture, xlat_hydra, xlat_fjordrally, xlat_mallard, xlat_sdlcolours and xlat_sdlwindow (by
# folder and name: xlat_starfall/script.h and so on) are on the include path only; they are never in SOURCES.
GEN		:=	$(CURDIR)/$(BUILD)/gen
SOURCES		:=	$(SDLRENDER_DIR)/source $(SDLRENDER_REPO)/engine/src $(SDLRENDER_REPO)/engine/ps3
SHADERS		:=	$(SDLRENDER_REPO)/apps/sprites/shaders
INCLUDES	:=	$(SDLRENDER_DIR)/source $(SDLRENDER_REPO)/engine/include $(SDLRENDER_REPO)/engine/ps3 \
			$(BREAKOUT_SRC) $(SDLRENDER_REPO)/translator/runtime $(GEN) \
			$(SDLRENDER_REPO)/tests/switch-host/xlat_sdlrender $(SDLRENDER_REPO)/tests/switch-host/xlat_sdlinput \
			$(SDLRENDER_REPO)/tests/switch-host/xlat_sdlaudio $(SDLRENDER_REPO)/tests/switch-host

SDLRENDER_TEST_FRAMES ?=
ifneq ($(strip $(SDLRENDER_TEST_FRAMES)),)
TESTFLAGS	:=	-DSDLRENDER_TEST_FRAMES=$(strip $(SDLRENDER_TEST_FRAMES))
endif
SDLRENDER_KEEP_SHAPE ?=
ifneq ($(filter-out 0,$(strip $(SDLRENDER_KEEP_SHAPE))),)
TESTFLAGS	+=	-DSDLRENDER_KEEP_SHAPE
endif

# The generated file guest.c includes, and the id main.c finds the package's files by.
PROGRAMFLAGS	:=	-DSDLRENDER_GUEST_C='"$(PROGRAM).c"' -DSDLRENDER_APPID='"$(APPID)"' $(SCRIPTFLAGS)

# The program's files: what makes them, or nothing. ppu_rules copies PKGFILES's contents into the package, beside
# USRDIR. BUILDDIR is this build folder in both of make's runs.
ifeq ($(PROGRAM),capture)
ASSETS		:=	$(CAPTURE_PORT)/CREDITS.txt $(SDLRENDER_REPO)/engine/src/font8x8.c \
			$(wildcard $(CAPTURE_PORT)/PIL/*.py $(CAPTURE_PORT)/tools/*.py $(CAPTURE_PORT)/levels/*) \
			$(CAPTURE_PORT)/music.c $(CAPTURE_PORT)/make-music.sh $(CAPTURE_PORT)/compat/stdckdint.h $(CAPTURE_PORT)/romfs.sha256 \
			$(wildcard $(CAPTURE_SRC)/platform/host/external/libxm/*)
else ifeq ($(PROGRAM),hydra)
ASSETS		:=	$(HYDRA_PORT)/CREDITS.txt $(HYDRA_PORT)/make-files.sh $(HYDRA_PORT)/sheets.py $(HYDRA_PORT)/romfs.sha256 \
			$(SDLRENDER_REPO)/engine/src/font8x8.c $(SDLRENDER_REPO)/tools/assetc.py
else ifeq ($(PROGRAM),fjordrally)
ASSETS		:=	$(FJORDRALLY_PORT)/CREDITS.txt $(FJORDRALLY_PORT)/make-files.sh $(FJORDRALLY_PORT)/make-files.c \
			$(FJORDRALLY_PORT)/romfs.sha256 $(wildcard $(FJORDRALLY_PORT)/host/*.h)
else ifeq ($(PROGRAM),mallard)
ASSETS		:=	$(MALLARD_PORT)/CREDITS.txt $(MALLARD_PORT)/make-files.sh $(MALLARD_PORT)/draw.py $(MALLARD_PORT)/romfs.sha256 \
			$(SDLRENDER_REPO)/ports/hydra/synth.c $(SDLRENDER_REPO)/ports/hydra/score.h $(SDLRENDER_REPO)/ports/hydra/sheets.py \
			$(SDLRENDER_REPO)/engine/src/font8x8.c $(SDLRENDER_REPO)/tools/assetc.py
else
ASSETS		:=	$(wildcard $(SDLRENDER_REPO)/tests/switch/$(PROGRAM)/assets.py)
endif
ifneq ($(ASSETS),)
PKGFILES	=	$(BUILDDIR)/pkgfiles
endif

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------

CFLAGS		=	-std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell $(MACHDEP) $(TESTFLAGS) $(PROGRAMFLAGS) $(INCLUDE)

LDFLAGS		=	$(MACHDEP) -Wl,-Map,$(notdir $@).map

#---------------------------------------------------------------------------------
# any extra libraries we wish to link with the project
#---------------------------------------------------------------------------------
LIBS	:=	-lrsx -lgcm_sys -laudio -lio -lsysutil -lrt -llv2 -lm

#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:=

#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)

export VPATH	:=	$(foreach dir,$(SOURCES),$(abspath $(dir))) \
					$(foreach dir,$(SHADERS),$(abspath $(dir)))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

export BUILDDIR	:=	$(CURDIR)/$(BUILD)

#---------------------------------------------------------------------------------
# automatically build a list of object files for our project
#---------------------------------------------------------------------------------
CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c))) $(SHARED_CFILES)
VCGFILES	:=	$(foreach dir,$(SHADERS),$(notdir $(wildcard $(dir)/*.vcg)))
FCGFILES	:=	$(foreach dir,$(SHADERS),$(notdir $(wildcard $(dir)/*.fcg)))

VPOFILES	:=	$(VCGFILES:.vcg=.vpo)
FPOFILES	:=	$(FCGFILES:.fcg=.fpo)

export LD	:=	$(CC)

# Shader objects first: building each one (bin2o in the SDK's data_rules) also writes the header the C code
# includes, <name>_vpo.h or <name>_fpo.h.
export OFILES_SHADERS	:=	$(VPOFILES:=.o) $(FPOFILES:=.o)
export OFILES_SOURCES	:=	$(CFILES:.c=.o)
export OFILES	:=	$(OFILES_SHADERS) $(OFILES_SOURCES)
export HFILES	:=	$(addsuffix .h,$(subst .,_,$(VPOFILES) $(FPOFILES)))

#---------------------------------------------------------------------------------
# build a list of include paths
#---------------------------------------------------------------------------------
export INCLUDE	:=	$(foreach dir,$(INCLUDES), -I$(abspath $(dir))) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
					$(LIBPSL1GHT_INC) \
					-I$(CURDIR)/$(BUILD)

#---------------------------------------------------------------------------------
# build a list of library paths
#---------------------------------------------------------------------------------
export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib) \
					$(LIBPSL1GHT_LIB)

export OUTPUT	:=	$(CURDIR)/$(TARGET)
.PHONY: $(BUILD) clean

#---------------------------------------------------------------------------------
$(BUILD): $(GEN)/$(PROGRAM).c
	@[ -d $@ ] || mkdir -p $@
ifneq ($(ASSETS),)
	@rm -fr $(CURDIR)/romfs $(BUILDDIR)/pkgfiles $(BUILDDIR)/pkg/USRDIR/romfs
	@mkdir -p $(BUILDDIR)/pkgfiles/USRDIR
	@cp -R $(GEN)/romfs $(CURDIR)/romfs
	@cp -R $(GEN)/romfs $(BUILDDIR)/pkgfiles/USRDIR/romfs
endif
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
# The translated program, made again when its source, its Makefile or the translator changes.
$(GEN)/$(PROGRAM).c: $(PROGRAM_SRC) $(SDLRENDER_REPO)/translator/recomp.py \
		$(SDLRENDER_REPO)/tests/switch-host/xlat_$(PROGRAM)/generate.sh $(ASSETS)
	@test -x "$(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc" || { \
		echo "sdlrender: no devkitA64 at $(DEVKITPRO): mount the devkitpro-opt volume at /opt/devkitpro (see docs/sdlrender.md)" >&2; \
		exit 1; }
	@echo generate $(PROGRAM).c
	@mkdir -p $(GEN)
	@bash $(SDLRENDER_REPO)/tests/switch-host/xlat_$(PROGRAM)/generate.sh $(GEN)

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(CURDIR)/romfs $(OUTPUT).elf $(OUTPUT).self $(OUTPUT).fake.self $(OUTPUT).pkg $(OUTPUT).gnpdrm.pkg

#---------------------------------------------------------------------------------
run:
	ps3load $(OUTPUT).self

#---------------------------------------------------------------------------------
# The package is made in the build folder, after the program: only that run of make knows what the program is made from
# (with make -j, this one could start on the package before the program is there, or keep an old package).
pkg:	$(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile $(OUTPUT).pkg

#---------------------------------------------------------------------------------
else

DEPENDS	:=	$(OFILES:.o=.d)

# Switch Breakout's shared file, found by name only.
vpath frame.c $(BREAKOUT_SRC)

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT).self: $(OUTPUT).elf
$(OUTPUT).elf:	$(OFILES)

# The C objects include the generated shader headers, so they wait for them (make -j cannot race).
$(OFILES_SOURCES) : $(HFILES)

# A shader header is written by the rule that builds the shader's object.
%_vpo.h: %.vpo.o
	@test -f $@
%_fpo.h: %.fpo.o
	@test -f $@

-include $(DEPENDS)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
