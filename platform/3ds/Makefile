#---------------------------------------------------------------------------------
# Little Alchemy 2 for 3DS (devkitARM + libctru, .3dsx). Run from the top: make 3ds
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

PLATDIR		:=	$(patsubst %/,%,$(dir $(abspath $(firstword $(MAKEFILE_LIST)))))
TOPDIR		:=	$(abspath $(PLATDIR)/../..)
include $(DEVKITARM)/3ds_rules

TARGET		:=	LittleAlchemy2
BUILD		:=	build$(if $(AUTOTEST),-autotest)
SOURCES		:=	$(TOPDIR)/source $(PLATDIR)
DATA		:=	$(TOPDIR)/data

APP_TITLE		:=	Little Alchemy 2
APP_DESCRIPTION	:=	Combine elements to discover 720 more
APP_AUTHOR		:=	quatric
APP_VERSION	?=	$(if $(filter refs/tags/%,$(GITHUB_REF)),$(GITHUB_REF_NAME),$(shell sed -n 's:.*<version>\(.*\)</version>.*:\1:p' $(TOPDIR)/apps/LittleAlchemy2/meta.xml))

ARCH	:=	-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS	=	-O2 -Wall -Wno-misleading-indentation -mword-relocations -ffunction-sections $(ARCH) $(INCLUDE) \
			-D__3DS__ -DAPP_VERSION=\"$(APP_VERSION)\" $(if $(AUTOTEST),-DAUTOTEST)
ASFLAGS	:=	$(ARCH)
LDFLAGS	=	-specs=3dsx.specs $(ARCH) -Wl,-Map,$(notdir $*.map)

# lib3dsupdate (the update check) goes ahead of libctru; Tremor is devkitPro's 3ds-libvorbisidec
LIBS	:=	-l3dsupdate -lvorbisidec -logg -lctru -lm
LIBDIRS	:=	$(TOPDIR)/lib3dsupdate $(PORTLIBS) $(CTRULIB)

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT	:=	$(PLATDIR)/$(TARGET)$(if $(AUTOTEST),-autotest)
export VPATH	:=	$(SOURCES) $(DATA)
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CFILES		:=	$(filter-out $(if $(AUTOTEST),,autotest.c),$(CFILES))
BINFILES	:=	font.ttf logo.rgba

export LD	:=	$(CC)
export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES))
export OFILES_SOURCES	:=	$(CFILES:.c=.o)
export OFILES	:=	$(OFILES_BIN) $(OFILES_SOURCES)
export HFILES	:=	$(addsuffix .h,$(subst .,_,$(BINFILES)))
export INCLUDE	:=	-I$(TOPDIR)/source -I$(PLATDIR) $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)
export APP_ICON	:=	$(PLATDIR)/icon.png
export _3DSXDEPS	:=	$(OUTPUT).smdh
export _3DSXFLAGS	+=	--smdh=$(OUTPUT).smdh
export APP_TITLE APP_DESCRIPTION APP_AUTHOR

.PHONY: all $(BUILD) clean lib3dsupdate-lib

all: $(BUILD)

$(BUILD): lib3dsupdate-lib
	@mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(PLATDIR)/Makefile

lib3dsupdate-lib:
	@$(MAKE) --no-print-directory -C $(TOPDIR)/lib3dsupdate

clean:
	@echo clean ...
	@rm -fr build build-autotest $(PLATDIR)/$(TARGET)*.3dsx $(PLATDIR)/$(TARGET)*.smdh $(PLATDIR)/$(TARGET)*.elf $(PLATDIR)/*.map

else

DEPENDS	:=	$(OFILES:.o=.d)

$(OUTPUT).3dsx	:	$(OUTPUT).elf $(_3DSXDEPS)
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
