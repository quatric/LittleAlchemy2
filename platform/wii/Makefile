#---------------------------------------------------------------------------------
# Little Alchemy 2 for Wii (devkitPPC + libogc). Run from the top: make wii / make package
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITPPC)),)
$(error "Please set DEVKITPPC in your environment. export DEVKITPPC=<path to>devkitPPC")
endif

include $(DEVKITPRO)/libogc2/wii_rules

PLATDIR		:=	$(patsubst %/,%,$(dir $(abspath $(firstword $(MAKEFILE_LIST)))))
TOPDIR		:=	$(abspath $(PLATDIR)/../..)
TARGET		:=	LittleAlchemy2
BUILD		:=	build
SOURCES		:=	$(TOPDIR)/source $(PLATDIR) $(TOPDIR)/libwiiinput/source
DATA		:=	$(TOPDIR)/data

CFLAGS	= -O2 -Wall -Wno-misleading-indentation $(MACHDEP) $(INCLUDE)
# Version for the update check: the release tag when CI builds one, else meta.xml
APP_VERSION	?=	$(if $(filter refs/tags/%,$(GITHUB_REF)),$(GITHUB_REF_NAME),$(shell sed -n 's:.*<version>\(.*\)</version>.*:\1:p' $(TOPDIR)/apps/LittleAlchemy2/meta.xml))
CFLAGS	+=	-DAPP_VERSION=\"$(APP_VERSION)\"
LDFLAGS	=	$(MACHDEP) -Wl,-Map,$(notdir $@).map
LIBS	:=	-lfat -lvorbisidec -logg -lwiikeyboard -lwiiuse -lbte -lasnd -logc -lm
LIBS	:=	-lwiiupdate $(LIBS)
# portlibs/ppc: optional controller libraries; $(PORTLIBS): devkitPro's ppc-libvorbisidec
LIBDIRS	:=	$(TOPDIR)/portlibs/ppc $(PORTLIBS) $(TOPDIR)/libwiiinput
LIBDIRS	+=	$(TOPDIR)/libwiiupdate

# Wii U GamePad, Wii U Pro Controller and DualShock 3 support, on by default once
# scripts/build_controller_portlibs.sh has built their libraries into portlibs/
HAVE_PORTLIBS	:=	$(if $(wildcard $(TOPDIR)/portlibs/ppc/lib/libwupc.a),1,0)
WITH_WIIDRC	?=	$(HAVE_PORTLIBS)
WITH_WUPC	?=	$(HAVE_PORTLIBS)
WITH_SICKSAXIS	?=	$(HAVE_PORTLIBS)
ifeq ($(WITH_WIIDRC),1)
 CFLAGS += -DHAVE_WIIDRC
 LIBS := -lwiidrc $(LIBS)
endif
ifeq ($(WITH_WUPC),1)
 CFLAGS += -DHAVE_WUPC
 LDFLAGS += -Wl,-wrap,wiiuse_accept
 LIBS := -lwupc $(LIBS)
endif
ifeq ($(WITH_SICKSAXIS),1)
 CFLAGS += -DHAVE_SICKSAXIS
 LIBS := -lsicksaxis $(LIBS)
endif

# The .dol that goes into the Homebrew Channel package.
ifeq ($(NO_DOLXZ),1)
BOOT_DOL	=	$(TARGET).dol
else
BOOT_DOL	=	$(TARGET)-xz.dol
endif

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export VPATH	:=	$(SOURCES) $(DATA)
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CFILES		:=	$(filter-out sound.c autotest.c updatebox.c,$(CFILES))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))
export LD	:=	$(CC)
export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES))
export OFILES_SOURCES := $(CFILES:.c=.o)
export OFILES := $(OFILES_BIN) $(OFILES_SOURCES)
export HFILES := $(addsuffix .h,$(subst .,_,$(BINFILES)))
export INCLUDE	:=	-I$(TOPDIR)/source -I$(PLATDIR) $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(CURDIR)/$(BUILD) -I$(LIBOGC_INC)
export LIBPATHS	:= -L$(LIBOGC_LIB) $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: $(BUILD) clean package run libwiiupdate-lib

$(BUILD): $(TOPDIR)/source/elements.h libwiiupdate-lib
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(PLATDIR)/Makefile

libwiiupdate-lib:
	@$(MAKE) --no-print-directory -C $(TOPDIR)/libwiiupdate

$(TOPDIR)/source/elements.h: $(TOPDIR)/tools/elements.txt $(TOPDIR)/tools/gen_elements.py
	@cd $(TOPDIR) && python3 tools/gen_elements.py

package: $(BUILD)
	@cp $(BOOT_DOL) $(TOPDIR)/apps/LittleAlchemy2/boot.dol
	@echo packaged apps/LittleAlchemy2/boot.dol

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).elf $(OUTPUT).dol $(OUTPUT)-xz.dol $(OUTPUT).elf.map

run:
	wiiload $(TARGET).dol

else

DEPENDS	:=	$(OFILES:.o=.d)
#---------------------------------------------------------------------------------
# Self-extracting xz-compressed copy of the .dol (FIX94's dolxz, see
# scripts/dolxz.sh). It is the default target; NO_DOLXZ=1 skips it.
#---------------------------------------------------------------------------------
ifneq ($(NO_DOLXZ),1)
$(OUTPUT)-xz.dol: $(OUTPUT).dol
	@echo compressing ... $(notdir $@)
	@sh $(TOPDIR)/scripts/dolxz.sh $< $@
endif

$(OUTPUT).dol: $(OUTPUT).elf
$(OUTPUT).elf: $(OFILES)
$(OFILES_SOURCES) : $(HFILES)

%.ttf.o	%_ttf.h :	%.ttf
	@echo $(notdir $<)
	$(bin2o)

# data/logo.rgba: u16 width, u16 height (big-endian), then RGBA pixels
%.rgba.o	%_rgba.h :	%.rgba
	@echo $(notdir $<)
	$(bin2o)

-include $(DEPENDS)
endif
