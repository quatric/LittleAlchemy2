#---------------------------------------------------------------------------------
# Little Alchemy 2 for Wii, Wii U, 3DS, DS and Switch.
#
#   make / make wii     Wii       platform/wii/LittleAlchemy2.dol (+ -xz.dol)
#   make package        Wii       apps/LittleAlchemy2/boot.dol (Homebrew Channel layout)
#   make wiiu           Wii U     platform/wiiu/LittleAlchemy2.wuhb (Aroma)
#   make 3ds            3DS       platform/3ds/LittleAlchemy2.3dsx
#   make nds            DS        platform/nds/LittleAlchemy2.nds
#   make switch         Switch    platform/switch/LittleAlchemy2.nro
#   make dist           every console's release zip in dist/
#   make AUTOTEST=1 <console>   the in-app test harness build (see tests/README.md)
#---------------------------------------------------------------------------------
CONSOLES	:=	wii wiiu 3ds nds switch

.PHONY: all package clean dist host $(CONSOLES) $(addprefix clean-,$(CONSOLES))

all: wii

$(CONSOLES):
	@$(MAKE) --no-print-directory -C platform/$@

package:
	@$(MAKE) --no-print-directory -C platform/wii package

clean: $(addprefix clean-,$(CONSOLES))
	@rm -rf dist build/host

$(addprefix clean-,$(CONSOLES)):
	@$(MAKE) --no-print-directory -C platform/$(patsubst clean-%,%,$@) clean

# the desktop harness (tools/host): scripted sessions with screenshots, no console needed
host:
	@mkdir -p build/host
	cc -O2 -Wall -o build/host/host tools/host/host.c source/game.c source/gfx.c source/icons.c source/autotest.c -lm

dist:
	@sh scripts/dist.sh $(CONSOLES)
