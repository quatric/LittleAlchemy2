#---------------------------------------------------------------------------------
# Little Alchemy 2 for the Switch (devkitA64 + libnx, .nro). Run from the top: make switch
#   make -C platform/switch [AUTOTEST=1]  ->  platform/switch/LittleAlchemy2[-autotest].nro
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>devkitPro")
endif

PLATDIR		:=	$(patsubst %/,%,$(dir $(abspath $(firstword $(MAKEFILE_LIST)))))
TOPDIR		:=	$(abspath $(PLATDIR)/../..)
BUILD		:=	$(PLATDIR)/build$(if $(AUTOTEST),-autotest)
TARGET		:=	LittleAlchemy2$(if $(AUTOTEST),-autotest)
APP_VERSION	?=	$(if $(filter refs/tags/%,$(GITHUB_REF)),$(GITHUB_REF_NAME),$(shell sed -n 's:.*<version>\(.*\)</version>.*:\1:p' $(TOPDIR)/apps/LittleAlchemy2/meta.xml))

PORTLIBS	:=	$(DEVKITPRO)/portlibs/switch
LIBNX		:=	$(DEVKITPRO)/libnx
export PATH	:=	$(DEVKITPRO)/devkitA64/bin:$(DEVKITPRO)/tools/bin:$(PATH)
CC			:=	$(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc

# The game draws a 960 x 720 picture of its 640 x 480 layout, centred on the 1280 x 720 screen.
ARCH		:=	-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS		:=	-O2 -Wall -Wno-misleading-indentation -ffunction-sections $(ARCH) -D__SWITCH__ -DFBW=960 -DFBH=720 \
				-DAPP_VERSION=\"$(APP_VERSION)\" $(if $(AUTOTEST),-DAUTOTEST) \
				-I$(TOPDIR)/source -I$(PLATDIR) -I$(BUILD) -I$(PORTLIBS)/include -isystem $(LIBNX)/include \
				-I$(TOPDIR)/libswitchinput/include -I$(TOPDIR)/libswitchupdate/include
LDFLAGS		:=	-specs=$(LIBNX)/switch.specs $(ARCH) -L$(TOPDIR)/libswitchinput/lib -L$(TOPDIR)/libswitchupdate/lib \
				-L$(PORTLIBS)/lib -L$(LIBNX)/lib
LIBS		:=	-lswitchinput -lswitchupdate -lvorbisidec -logg -lnx -lm

SRCS		:=	$(filter-out $(if $(AUTOTEST),,%/autotest.c),$(wildcard $(TOPDIR)/source/*.c)) $(PLATDIR)/main.c
OBJS		:=	$(patsubst %.c,$(BUILD)/%.o,$(notdir $(SRCS))) $(BUILD)/font_ttf.o $(BUILD)/logo_rgba.o

.PHONY: all clean libs
all: $(PLATDIR)/$(TARGET).nro

libs:
	@$(MAKE) --no-print-directory -C $(TOPDIR)/libswitchinput
	@$(MAKE) --no-print-directory -C $(TOPDIR)/libswitchupdate

# the font and the logo as linked data, with a header each (font_ttf, font_ttf_size, ...)
$(BUILD)/font_ttf.o $(BUILD)/font_ttf.h: $(TOPDIR)/data/font.ttf
	@mkdir -p $(BUILD)
	@bin2s -a 4 -H $(BUILD)/font_ttf.h $< | $(CC) -x assembler-with-cpp $(ARCH) -c - -o $(BUILD)/font_ttf.o
$(BUILD)/logo_rgba.o $(BUILD)/logo_rgba.h: $(TOPDIR)/data/logo.rgba
	@mkdir -p $(BUILD)
	@bin2s -a 4 -H $(BUILD)/logo_rgba.h $< | $(CC) -x assembler-with-cpp $(ARCH) -c - -o $(BUILD)/logo_rgba.o

$(BUILD)/%.o: $(TOPDIR)/source/%.c $(BUILD)/font_ttf.h $(BUILD)/logo_rgba.h
	@mkdir -p $(BUILD)
	@echo $(notdir $<)
	@$(CC) $(CFLAGS) -MMD -c $< -o $@
$(BUILD)/main.o: $(PLATDIR)/main.c $(BUILD)/font_ttf.h $(BUILD)/logo_rgba.h
	@mkdir -p $(BUILD)
	@echo main.c
	@$(CC) $(CFLAGS) -MMD -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJS) | libs
	@echo linking ... $(notdir $@)
	@$(CC) $(LDFLAGS) $(OBJS) $(LIBS) -o $@
$(BUILD)/$(TARGET).nacp:
	@mkdir -p $(BUILD)
	@nacptool --create "Little Alchemy 2" "quatric" "$(APP_VERSION)" $@
$(PLATDIR)/$(TARGET).nro: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).nacp
	@elf2nro $< $@ --icon=$(PLATDIR)/icon.jpg --nacp=$(BUILD)/$(TARGET).nacp
	@echo built ... $(notdir $@)

clean:
	@echo clean ...
	@rm -rf $(PLATDIR)/build $(PLATDIR)/build-autotest $(PLATDIR)/LittleAlchemy2*.nro

-include $(OBJS:.o=.d)
