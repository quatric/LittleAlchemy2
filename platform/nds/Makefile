#---------------------------------------------------------------------------------
# Little Alchemy 2 for the DS (devkitARM + libnds/calico, .nds). Run from the top: make nds
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

PLATDIR		:=	$(patsubst %/,%,$(dir $(abspath $(firstword $(MAKEFILE_LIST)))))
TOPDIR		:=	$(abspath $(PLATDIR)/../..)
include $(DEVKITARM)/ds_rules

TARGET		:=	LittleAlchemy2
BUILD		:=	build$(if $(AUTOTEST),-autotest)
SOURCES		:=	$(TOPDIR)/source $(PLATDIR)
DATA		:=	$(TOPDIR)/data

GAME_TITLE		:=	Little Alchemy 2
GAME_SUBTITLE1	:=	Combine elements, discover 720 more
GAME_SUBTITLE2	:=	quatric
GAME_ICON		:=	$(PLATDIR)/icon.bmp
APP_VERSION	?=	$(if $(filter refs/tags/%,$(GITHUB_REF)),$(GITHUB_REF_NAME),$(shell sed -n 's:.*<version>\(.*\)</version>.*:\1:p' $(TOPDIR)/apps/LittleAlchemy2/meta.xml))

# The DS draws a 384 x 288 picture of the 640 x 480 layout (FBW/FBH), keeps at most 40 small icons in
# its 4 MB (ICON_CACHE_MAX), only has the synthesized effects (SND_NO_PACK) and keeps the discovery
# popup's rays still (POPUP_STILL).
ARCH	:=	-march=armv5te -mtune=arm946e-s
CFLAGS	=	-O2 -Wall -Wno-misleading-indentation -ffunction-sections -fdata-sections $(ARCH) $(INCLUDE) -DARM9 \
			-DFBW=384 -DFBH=288 -DICON_CACHE_MAX=40 -DSND_NO_PACK -DPOPUP_STILL $(if $(AUTOTEST),-DGAME_PROF) \
			-DAPP_VERSION=\"$(APP_VERSION)\" $(if $(AUTOTEST),-DAUTOTEST)
ASFLAGS	:=	$(ARCH)
LDFLAGS	=	-specs=ds_arm9.specs $(ARCH) -Wl,--gc-sections -Wl,-Map,$(notdir $*.map)

LIBS	:=	-lfat -lnds9 -lm
LIBDIRS	:=	$(LIBNDS)

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT	:=	$(PLATDIR)/$(TARGET)$(if $(AUTOTEST),-autotest)
export VPATH	:=	$(SOURCES) $(DATA)
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CFILES		:=	$(filter-out updatebox.c $(if $(AUTOTEST),,autotest.c),$(CFILES))
BINFILES	:=	font.ttf logo.rgba

export LD	:=	$(CC)
export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES))
export OFILES_SOURCES	:=	$(CFILES:.c=.o)
export OFILES	:=	$(OFILES_BIN) $(OFILES_SOURCES)
export HFILES	:=	$(addsuffix .h,$(subst .,_,$(BINFILES)))
export INCLUDE	:=	-I$(TOPDIR)/source -I$(PLATDIR) $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)
export GAME_TITLE GAME_SUBTITLE1 GAME_SUBTITLE2 GAME_ICON

.PHONY: all $(BUILD) clean

all: $(BUILD)

$(BUILD):
	@mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(PLATDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr build build-autotest $(PLATDIR)/$(TARGET)*.nds $(PLATDIR)/$(TARGET)*.elf $(PLATDIR)/*.map

else

DEPENDS	:=	$(OFILES:.o=.d)

$(OUTPUT).nds	:	$(OUTPUT).elf
$(OUTPUT).elf	:	$(OFILES)
$(OFILES_SOURCES) : $(HFILES)

%.ttf.o	%_ttf.h :	%.ttf
	@echo $(notdir $<)
	@$(bin2o)

%.rgba.o	%_rgba.h :	%.rgba
	@echo $(notdir $<)
	@$(bin2o)

-include $(DEPENDS)

endif
