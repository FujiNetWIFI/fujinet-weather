PRODUCT = weather
PRODUCT_UPPER = WEATHER
PLATFORMS += adam
PLATFORMS += apple2
PLATFORMS += atari-pas
PLATFORMS += c64
PLATFORMS += coco
PLATFORMS += msdos
PLATFORMS += pmd85
#PLATFORMS += vic20

# You can run 'make <platform>' to build for a specific platform,
# or 'make <platform>/<target>' for a platform-specific target.
# Example shortcuts:
#   make coco        → build for coco (CoCo 1/2)
#   make coco3       → build for CoCo 3
#   make coco-dist   → combined disk with loader + both CoCo binaries
#   make apple2/disk → build the 'disk' target for apple2

# SRC_DIRS may use the literal %PLATFORM% token.
# It expands to the chosen PLATFORM plus any of its combos.
SRC_DIRS = %PLATFORM%/src %PLATFORM%

# FUJINET_LIB can be
# - a version number such as 4.7.6 
# - a directory which contains the libs for each platform
# - a zip file with an archived fujinet-lib
# - a URL to a git repo
# - empty which will use whatever is the latest
# - undefined, no fujinet-lib will be used
FUJINET_LIB = 5.1.1

# HIRESTXT_LIB can be
# - a version number such as 0.5.0.2
# - a directory which contains the built library
# - a URL to a git repo
# - empty which will use whatever is the latest
# - undefined, no hirestxt-mod will be used
# Only used for coco/dragon builds.
#HIRESTXT_LIB =

# Define extra dirs ("combos") that expand with a platform.
# Format: platform+=combo1,combo2
PLATFORM_COMBOS = \
  vic20+=vic20-rom \
  atari-pas+=atari

CFLAGS_EXTRA_COCO = -Wno-const

ifeq ($(MAKE_COCO3),COCO3)
	CFLAGS_EXTRA_COCO += -DCOCO3
	LDFLAGS_EXTRA_COCO = --org=1000 --limit=7E00
endif

ifeq ($(PLATFORM),apple2)
	CFLAGS_EXTRA_APPLE2  += -DAPPLE2
	LDFLAGS_EXTRA_APPLE2 += --start-addr 0x4000 --ld-args -D,__HIMEM__=0xBF00 -m $(BUILD_EXEC).map
endif

# PMD 85: drop z88dk's generic console and its font (~1.6 KB) linked by the
# startup code; all drawing is done by pmd85/src/draw*.
LDFLAGS_EXTRA_PMD85 = -pragma-redirect:fputc_cons_generic=fputc_cons_none


# Support 'make coco3'
coco3:
	$(MAKE) coco MAKE_COCO3=COCO3

# Generated CoCo 3 charset header (2bpp), built from the MS-DOS port's font.
COCO3_CHARSET_H = coco/src/charset_coco3.h

$(COCO3_CHARSET_H): coco/support/cvt_msdos_font.py msdos/src/ascii.c
	python3 coco/support/cvt_msdos_font.py

# Only regenerate during COCO3 builds.
ifeq ($(MAKE_COCO3),COCO3)
coco/r2r:: $(COCO3_CHARSET_H)
endif

# These need the Pillow Python package, so the build uses their committed output.
# Run them by hand after changing a source image.
.PHONY: coco3-icons pmd85-bitmap

# Source PNGs are outside the repo, in $MM_ICONS_DIR.
coco3-icons:
	python3 coco/support/cvt_icons.py

pmd85-bitmap:
	python3 pmd85/support/png2pmd.py pmd85/assets/bitmap.png pmd85/assets/bitmap-pmd85.h

atari: atari-pas

# OSI Challenger 1P with the FujiNet card: cc65 and the card's FujiBus pipe
# (osic1p/). Not in PLATFORMS: fujinet-lib main has no osic1p target yet,
# so FUJINET_LIB is a checkout that has it (FNLIB_OSI), and it builds on the
# host. One source, two programs: OSI_LAYOUT is the screen the program draws
# for, 24 (the stock 24x24) or 48 (48x12), r2r/osic1p/weather.bin for one.
# osic1p-dist builds both and packs them with the boot track into
# r2r/osic1p/weather.65d (osic1p/tools/build.sh). The program loads at $1000;
# its data sits below it, in LOWBSS (osic1p/src/weather.cfg).
#   make PLATFORMS=osic1p OSI_LAYOUT=48 osic1p
#   make osic1p-dist
OSI_LAYOUT ?= 24
FNLIB_OSI ?= $(HOME)/Workspace/fnlib-osic1p
ifeq ($(PLATFORM),osic1p)
  FUJINET_LIB = $(FNLIB_OSI)
endif
CFLAGS_EXTRA_OSIC1P = -Os -DOSI_LAYOUT=$(OSI_LAYOUT) $(WX_DEFS)
LDFLAGS_EXTRA_OSIC1P = -C osic1p/src/weather.cfg --start-addr 0x1000 \
                       -m $(CURDIR)/build/weather-osic1p-$(OSI_LAYOUT).map
EXECUTABLE_EXTRA_DEPS_OSIC1P = osic1p/src/weather.cfg
OSIOBJ = build/osic1p/osic1p/src
$(OSIOBJ)/wx.o $(OSIOBJ)/net.o: CFLAGS += --bss-name LOWBSS

.PHONY: osic1p-dist
osic1p-dist:
	FNLIB_OSI=$(FNLIB_OSI) WX_DEFS='$(WX_DEFS)' osic1p/tools/build.sh

include mekkogx/toplevel-rules.mk

# If you need to add extra platform-specific steps, do it below:
#   coco/r2r:: coco/custom-step1
#   coco/r2r:: coco/custom-step2
# or
#   apple2/disk: apple2/custom-step1 apple2/custom-step2

ATARI_DISK = r2r/atari-pas/weather.atr
ATARI_DISK_DIR = _cache/atari-pas/disk

atari-pas/r2r:: $(ATARI_DISK)

$(ATARI_DISK): r2r/atari-pas/weather.xex $(wildcard atari/disk/*)
	rm -rf $(ATARI_DISK_DIR)
	mkdir -p $(ATARI_DISK_DIR)
	cp atari/disk/* $(ATARI_DISK_DIR)/
	cp r2r/atari-pas/weather.xex $(ATARI_DISK_DIR)/AUTORUN.SYS
	dir2atr -S -b Dos25 $@ $(ATARI_DISK_DIR)

clean::
	rm -f atari/tmp*

# PMD 85 ROM module: auto-booting cartridge image made from the plain binary
PMD85_BIN = r2r/pmd85/$(PRODUCT).bin
PMD85_RMM = r2r/pmd85/$(PRODUCT).rmm
PMD85_MKRMM = pmd85/support/mkrmm.py

pmd85/r2r:: $(PMD85_RMM)

$(PMD85_RMM): $(PMD85_BIN) $(PMD85_MKRMM)
	python3 $(PMD85_MKRMM) $< $@

# PMD 85 asset dependencies. The generated files are kept in the repository;
# the font is rebuilt when its source or converter changes, the bitmap only
# by 'make pmd85-bitmap'.
# (OBJS is not known yet when this Makefile is read, so object paths are spelled out.)
PMD85_ASSETS = pmd85/assets
PMD85_OBJ_DIR = $(BUILD_DIR)/pmd85/pmd85/src
# font data: Atari font converted to PMD 85 column order, included by font.asm
$(PMD85_OBJ_DIR)/font.o: $(PMD85_ASSETS)/weather-pmd85.fnt
$(PMD85_ASSETS)/weather-pmd85.fnt: $(PMD85_ASSETS)/weather.fnt pmd85/support/fnt2pmd.py
	python3 pmd85/support/fnt2pmd.py $< $@
# bitmap data: weather icons, digits etc., included by bitmap.c
$(PMD85_OBJ_DIR)/bitmap.o: $(PMD85_ASSETS)/bitmap-pmd85.h

# Variables for coco-dist
R2R_PRODUCT = r2r/coco/$(PRODUCT)
COCO_DISK = $(R2R_PRODUCT).dsk

# Combined CoCo 1/2 + CoCo 3 disk, with loader that auto-detects model.
coco-dist:
	$(MAKE) clean
	rm -rf build
	$(MAKE) coco
	mv $(R2R_PRODUCT).bin $(R2R_PRODUCT)1.bin

	rm -rf build
	$(MAKE) coco3
	mv $(R2R_PRODUCT).bin $(R2R_PRODUCT)3.bin

	cmoc -DPRODUCT=\"$(PRODUCT_UPPER)\" -o $(R2R_PRODUCT).bin support/coco/loader.c

	$(RM) $(COCO_DISK)
	decb dskini $(COCO_DISK)
	echo RUNM\"$(PRODUCT_UPPER)\" > build/coco/autoexec.bas
	decb copy -t -0 build/coco/autoexec.bas $(COCO_DISK),AUTOEXEC.BAS
	decb copy -b -2 $(R2R_PRODUCT).bin $(COCO_DISK),$(PRODUCT_UPPER).BIN
	decb copy -b -2 $(R2R_PRODUCT)1.bin $(COCO_DISK),$(PRODUCT_UPPER)1.BIN
	decb copy -b -2 $(R2R_PRODUCT)3.bin $(COCO_DISK),$(PRODUCT_UPPER)3.BIN
