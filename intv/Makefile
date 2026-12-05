# intv/Makefile -- IntyBASIC build for the Intellivision FujiNet weather
# client.
#
# Standalone rather than wired into ../makefiles: those drive cc65-family C
# toolchains for the other platforms, and IntyBASIC/as1600 is a different
# toolchain entirely (same arrangement as the other IntyBASIC FujiNet
# clients, e.g. fujinet-iss-tracker/intv and fujinet-news/clients/intv).
#
# Override INTYBASIC/AS1600/LIBDIR on the command line if your tools
# aren't on PATH, e.g.:
#   make INTYBASIC=/path/to/intybasic LIBDIR=/path/to/IntyBASIC/intybasic

INTYBASIC ?= intybasic
AS1600    ?= as1600
LIBDIR    ?= $(HOME)/Workspace/IntyBASIC/intybasic/

PRODUCT = weather
SOURCES = weather.bas fujinet.bas input.bas screen.bas constants.bas icons.bas

.PHONY: all clean run regen-icons

all: $(PRODUCT).bin $(PRODUCT).rom

$(PRODUCT).asm: $(SOURCES)
	$(INTYBASIC) weather.bas $(PRODUCT).asm $(LIBDIR)

# .bin + .cfg -- for loading from SD via the cartridge menu.
$(PRODUCT).bin: $(PRODUCT).asm
	$(AS1600) -o $(PRODUCT).bin -l $(PRODUCT).lst $(PRODUCT).asm

# .rom -- Intellicart format, for jzIntv and network boot.
$(PRODUCT).rom: $(PRODUCT).asm
	$(AS1600) -o $(PRODUCT).rom $(PRODUCT).asm

run: $(PRODUCT).rom
	./run.sh

# Regenerate icons.bas from the Adam port's sprite patterns (needs python3;
# Pillow only for the preview image). icons.bas is committed, so this is
# only needed after changing the recipes in workfiles/mkicons.py.
regen-icons:
	python3 workfiles/mkicons.py icons.bas workfiles/preview.png

clean:
	rm -f $(PRODUCT).asm $(PRODUCT).bin $(PRODUCT).cfg $(PRODUCT).rom $(PRODUCT).lst
