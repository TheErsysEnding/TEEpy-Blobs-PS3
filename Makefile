.SUFFIXES:
ifeq ($(strip $(PSL1GHT)),)
$(error "PSL1GHT nicht gesetzt: export PS3DEV=/usr/local/ps3dev PSL1GHT=/usr/local/ps3dev PORTLIBS=/usr/local/ps3dev/portlibs/ppu")
endif

# TEEpy Blobs - PS3 (PSL1GHT + Tiny3D). PSL1GHT-Makefiles vertragen keine Leerzeichen im Projektpfad.
TITLE		:=	TEEpy Blobs
APPID		:=	TEEB00001
CONTENTID	:=	UP0001-$(APPID)_00-0000000000000000
ICON0		:=	$(CURDIR)/assets/ICON0.PNG
TARGET		:=	teepy-blobs
BUILD		:=	build

# AUTOTEST=<s>: Rundgang mit Bildschirmfotos und Bot (nur RPCS3, eigenes Spiel TEEB00090)
ifdef AUTOTEST
TITLE		:=	TEEpy Blobs [BOT]
APPID		:=	TEEB00090
CONTENTID	:=	UP0001-$(APPID)_00-0000000000000000
TARGET		:=	teepy-blobs-autotest$(AUTOTEST)
BUILD		:=	build-autotest$(AUTOTEST)
endif

include $(PSL1GHT)/ppu_rules

SOURCES		:=	source source/platform
DATA		:=	data
INCLUDES	:=	source

LIBS		:=	-ltiny3d -lrsx -lsimdmath -lgcm_sys -lio -lsysutil -lrt -llv2 -lpngdec -lsysmodule -laudio -lm

CFLAGS		=	-O2 -Wall -mcpu=cell $(MACHDEP) $(INCLUDE) -DAPP_ID=\"$(APPID)\"
ifdef AUTOTEST
CFLAGS		+=	-DAUTOTEST_SECONDS=$(AUTOTEST)
endif
LDFLAGS		=	$(MACHDEP) -Wl,-Map,$(notdir $@).map

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) $(foreach dir,$(DATA),$(CURDIR)/$(dir))
export DEPSDIR	:=	$(CURDIR)/$(BUILD)
export BUILDDIR	:=	$(CURDIR)/$(BUILD)
CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
export LD	:=	$(CC)
export OFILES	:=	$(CFILES:.c=.o)
export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) $(LIBPSL1GHT_INC) -I$(CURDIR)/$(BUILD) -I$(PORTLIBS)/include
export LIBPATHS	:=	$(LIBPSL1GHT_LIB) -L$(PORTLIBS)/lib
export PKGFILES	:=	$(CURDIR)/pkgfiles

.PHONY: $(BUILD) clean pkg assets
.SECONDARY: $(OFILES)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

# Grafiken bzw. Musik/Sounds (nur Stimmen) neu erzeugen (Pillow + numpy)
assets:
	@python3 tools/make_assets.py
	@cd tools && python3 make_audio.py

pkg: $(BUILD)
	@rm -rf pkgfiles && mkdir -p pkgfiles/USRDIR
	@cp -R assets/USRDIR/gfx assets/USRDIR/sfx assets/USRDIR/music pkgfiles/USRDIR/
	@cp legal/LIZENZEN.txt pkgfiles/USRDIR/
	@cp assets/PIC1.PNG pkgfiles/
	@rm -f $(OUTPUT).pkg
	@$(MAKE) --no-print-directory $(OUTPUT).pkg

clean:
	@rm -fr build build-autotest* pkgfiles *.elf *.self *.pkg *.map

else

DEPENDS	:=	$(OFILES:.o=.d)

$(OUTPUT).self: $(OUTPUT).elf
$(OUTPUT).elf:	$(OFILES)

-include $(DEPENDS)

endif
