# Linux host, Steam Fallout 4 1.11.240 / F4SE 0.7.9
VERSION = 0.1.0
HUD_HEADERS = src/stock.h src/confirmation.h src/preview.h src/runtime.h src/overlay.h src/menu.h src/editor.h src/hud.h src/workspace.h src/layers.h src/input.h src/layout.h src/scaleform.h
ZIP = dist/Bartender-$(VERSION).zip
DIAG = build/diagnostics/Bartender-$(VERSION)-diag.zip
MINGW_LIB ?= /usr/x86_64-w64-mingw32/sys-root/mingw/lib
WIN = --target=x86_64-w64-windows-gnu -std=c++17 -Wall -Wextra -Werror -Isrc -fms-extensions -ffreestanding -fno-exceptions -fno-rtti -fno-ident
SMALL = -Oz -flto=thin -fno-inline-functions -ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables
LINK = -mi386pep --no-insert-timestamp --nxcompat --dynamicbase --high-entropy-va
LIBS = -L$(MINGW_LIB) -lmsvcrt -lkernel32 -luser32
LLVM_ROOT ?= $(or $(firstword $(wildcard build/llvm/usr ../F3dialog/build/llvm/usr)),/usr)
ifneq ($(wildcard $(LLVM_ROOT)/bin/ld.lld),)
LLD ?= LD_LIBRARY_PATH="$(LLVM_ROOT)/lib64$${LD_LIBRARY_PATH:+:$$LD_LIBRARY_PATH}" "$(LLVM_ROOT)/bin/ld.lld"
endif
LLD ?= ld.lld

HAXE ?= $(or $(firstword $(wildcard build/haxe_*/haxe ../F3dialog/build/haxe_*/haxe)),haxe)
SWF = -swf-version 11.2 -D swf-header=1280:720:30:000000 -D dontWaitStage
NODE_PATH ?= $(or $(firstword $(wildcard build/node_modules ../F3dialog/build/node_modules)),build/node_modules)
WINE = WINEPREFIX="$(CURDIR)/build/wine" WINEDEBUG=-all WINEDLLOVERRIDES='mscoree,mshtml=' DISPLAY='' WAYLAND_DISPLAY='' wine64

.PHONY: all release diagnostics test test-host test-menu audit
all: release
release: $(ZIP)
diagnostics: $(DIAG)

build dist:
	mkdir -p $@

build/Bartender.dll: src/plugin.cpp $(HUD_HEADERS) src/diagnostics.h Makefile | build
	clang++ $(WIN) $(SMALL) -c $< -o build/plugin.o
	$(LLD) -m i386pep $(LINK) --dll -e DllMain -s --gc-sections --icf=safe -o $@ build/plugin.o $(LIBS)

build/diagnostics/Bartender.dll: src/plugin.cpp $(HUD_HEADERS) src/diagnostics.h Makefile | build
	mkdir -p $(@D)
	clang++ $(WIN) -DBARTENDER_DIAGNOSTICS -funwind-tables -Os -c $< -o $(@D)/plugin.o
	ld $(LINK) --dll -e DllMain -s -o $@ $(@D)/plugin.o $(LIBS)

$(ZIP): build/Bartender.dll | dist
$(DIAG): build/diagnostics/Bartender.dll
$(ZIP) $(DIAG): tools/package.py
	python3 tools/package.py $@ $(filter %.dll,$^)

# Build the F3dialog reference fixture here, never in the reference project.
F3 ?= ../F3dialog
build/layout-fixture: $(F3)/tests/scaleform.cpp $(F3)/src/scaleform.h $(F3)/src/placement.h $(F3)/src/hud_bounds.h $(F3)/src/dialogue.h Makefile | build
	$(CXX) -DF3_DIAGNOSTICS -std=c++20 -I$(F3)/src -Wall -Wextra -Werror $< -o $@

build/Layout.hx: build/layout-fixture
	./build/layout-fixture --fixture > $@

build/editor-tests: tests/editor.cpp $(HUD_HEADERS) Makefile | build
	$(CXX) -std=c++17 -Isrc -Wall -Wextra -Werror $< -o $@

build/Native.hx: build/editor-tests tests/hud.tsv
	./build/editor-tests --fixture > $@.tmp
	mv $@.tmp $@

build/test.swf: tests/Fixture.hx build/Layout.hx build/Native.hx Makefile
	$(HAXE) -cp tests -cp build -main Fixture $(SWF) -swf $@

test-menu: build/test.swf
	NODE_PATH="$(abspath $(NODE_PATH))" node tests/menu.cjs

build/native-tests: tests/native.cpp src/diagnostics.h src/input.h src/layout.h src/runtime.h Makefile | build
	$(CXX) -std=c++17 -Isrc -Wall -Wextra -Werror $< -o $@

test: release diagnostics build/native-tests build/editor-tests
	./build/editor-tests
	./build/native-tests
	python3 -m unittest discover -s tests

audit: build/native-tests
	./build/native-tests "$(DATA)/../Fallout4.exe"

HOST_SECTIONS = --section-start=.targets=0x141044000 --section-start=.alloc=0x141657000 --section-start=.models=0x143273000 \
                --section-start=.uisound=0x141086000 \
                --section-start=.makeui=0x140a72000 --section-start=.loader=0x141b1b000 --section-start=.globals=0x1430e8000 --section-start=.heap=0x143dbd000 --section-start=.devices=0x141674000 --section-start=.menu=0x141a80000 \
                --section-start=.movie=0x141ac0000 --section-start=.vtables=0x14267e000 --section-start=.reloc=0x143dbe000
build/host.exe: tests/host.cpp tests/host.s $(HUD_HEADERS) Makefile | build
	clang++ $(WIN) -funwind-tables -O2 -c tests/host.cpp -o build/host.o
	clang --target=x86_64-w64-windows-gnu -c tests/host.s -o build/fixture.o
	ld $(LINK) --image-base=0x140000000 $(HOST_SECTIONS) -e start -o $@ build/host.o build/fixture.o $(LIBS)

test-host: build/host.exe build/Bartender.dll build/diagnostics/Bartender.dll
	mkdir -p build/Data/F4SE/Plugins build/diagnostics/Data/F4SE/Plugins
	printf '[Offsets]\r\nHealth=37,-53,115\r\n' > build/Data/F4SE/Plugins/Bartender.ini
	cp build/Data/F4SE/Plugins/Bartender.ini build/diagnostics/Data/F4SE/Plugins/
	cd build && BARTENDER_STOCK_TEST=1 $(WINE) host.exe
	cp build/host.exe build/diagnostics/
	cd build/diagnostics && : > Bartender.log && $(WINE) host.exe
	grep 'HUD editor ready' build/diagnostics/Bartender.log
	grep 'Menu sounds unavailable' build/diagnostics/Bartender.log
	grep 'Dialogue choices ready' build/diagnostics/Bartender.log
	grep 'Editor flat renderer ready' build/diagnostics/Bartender.log
	! grep 'Editor HUD colour unavailable' build/diagnostics/Bartender.log
	grep 'Preview HUD renderer ready' build/diagnostics/Bartender.log
	grep 'Preview flat renderer fallback' build/diagnostics/Bartender.log
	grep 'First chance 00000000C0000094' build/diagnostics/Bartender.log
