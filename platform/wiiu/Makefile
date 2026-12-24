#---------------------------------------------------------------------------------
# Little Alchemy 2 for Wii U (wut, Aroma .wuhb), built like GodModeU. Run from the top: make wiiu
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitPro")
endif

export DEVKITPPC ?= $(DEVKITPRO)/devkitPPC
export WUT_ROOT ?= $(DEVKITPRO)/wut

PLATDIR		:=	$(patsubst %/,%,$(dir $(abspath $(firstword $(MAKEFILE_LIST)))))
TOPDIR		:=	$(abspath $(PLATDIR)/../..)

# wut_rules reads these when it is included, so they must come first.
APP_NAME		:=	Little Alchemy 2
APP_SHORTNAME	:=	Little Alchemy 2
APP_AUTHOR		:=	quatric
APP_ICON		:=	$(PLATDIR)/icon.png
APP_TV_SPLASH	:=	$(PLATDIR)/tv-splash.png
APP_DRC_SPLASH	:=	$(PLATDIR)/drc-splash.png
# the icon pack and the music and sound effects travel inside the .wuhb (/vol/content)
APP_CONTENT		:=	$(PLATDIR)/content

include $(WUT_ROOT)/share/wut_rules

TARGET		:=	LittleAlchemy2
BUILD		:=	build$(if $(AUTOTEST),-autotest)
SOURCES		:=	$(TOPDIR)/source $(PLATDIR)
DATA		:=	$(TOPDIR)/data

APP_VERSION	?=	$(if $(filter refs/tags/%,$(GITHUB_REF)),$(GITHUB_REF_NAME),$(shell sed -n 's:.*<version>\(.*\)</version>.*:\1:p' $(TOPDIR)/apps/LittleAlchemy2/meta.xml))
CFLAGS	=	-O2 -Wall -Wno-misleading-indentation -ffunction-sections $(MACHDEP) $(INCLUDE) -D__WIIU__ -D__WUT__ \
			-DAPP_VERSION=\"$(APP_VERSION)\" $(if $(AUTOTEST),-DAUTOTEST)
CXXFLAGS	=	$(CFLAGS)
LDFLAGS	=	$(RPXSPECS) $(MACHDEP) -Wl,-Map,$(notdir $*.map)

# libwiiuinput: every controller; libwiiuupdate: the update check. whb, coreinit, vpad, padscore,
# sndcore2, gx2, nn::ac and the SD card's devoptab all live in libwut.
LIBS	:=	-linput-wiiu -lwiiuupdate -lvorbisidec -logg -lwut -lm
LIBDIRS	:=	$(TOPDIR)/libwiiuinput $(TOPDIR)/libwiiuupdate $(PORTLIBS) $(WUT_ROOT)

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT	:=	$(PLATDIR)/$(TARGET)$(if $(AUTOTEST),-autotest)
export VPATH	:=	$(SOURCES) $(DATA)
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CFILES		:=	$(filter-out $(if $(AUTOTEST),,autotest.c),$(CFILES))
BINFILES	:=	font.ttf logo.rgba

export LD	:=	$(CC)
export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES))
export OFILES_SOURCES := $(CFILES:.c=.o)
export OFILES	:=	$(OFILES_BIN) $(OFILES_SOURCES)
export HFILES	:=	$(addsuffix .h,$(subst .,_,$(BINFILES)))
export INCLUDE	:=	-I$(TOPDIR)/source -I$(PLATDIR) $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: $(BUILD) clean all content libwiiuinput-lib libwiiuupdate-lib
.DEFAULT_GOAL := all

all: $(BUILD)

$(BUILD): libwiiuinput-lib libwiiuupdate-lib content
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(PLATDIR)/Makefile

# The controller library without the tablet and microphone parts the game has no use for.
libwiiuinput-lib:
	@$(MAKE) --no-print-directory -C $(TOPDIR)/libwiiuinput WITH_TABLET=0 WITH_MIC=0 PMIC_FIRM=none

libwiiuupdate-lib:
	@$(MAKE) --no-print-directory -C $(TOPDIR)/libwiiuupdate

# what goes into /vol/content: the icon pack and the audio pack, when they are there
content:
	@rm -rf $(APP_CONTENT) && mkdir -p $(APP_CONTENT)
	@[ ! -f $(TOPDIR)/apps/LittleAlchemy2/icons.bin ] || cp $(TOPDIR)/apps/LittleAlchemy2/icons.bin $(APP_CONTENT)/
	@[ ! -d $(TOPDIR)/apps/LittleAlchemy2/audio ] || cp -R $(TOPDIR)/apps/LittleAlchemy2/audio $(APP_CONTENT)/
	@touch $(APP_CONTENT)/.keep

clean:
	@echo clean ...
	@rm -fr build build-autotest content $(PLATDIR)/$(TARGET)*.elf $(PLATDIR)/$(TARGET)*.rpx $(PLATDIR)/$(TARGET)*.wuhb $(PLATDIR)/*.map

else

DEPENDS	:=	$(OFILES:.o=.d)

$(OUTPUT).wuhb: $(OUTPUT).rpx
$(OUTPUT).rpx: $(OUTPUT).elf
$(OUTPUT).elf: $(OFILES)
$(OFILES_SOURCES) : $(HFILES)

%.ttf.o	%_ttf.h :	%.ttf
	@echo $(notdir $<)
	@$(bin2o)

%.rgba.o	%_rgba.h :	%.rgba
	@echo $(notdir $<)
	@$(bin2o)

-include $(DEPENDS)

endif
