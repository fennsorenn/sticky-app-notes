# app-notes
#
#   make test               host-side unit tests of the list core
#   make check-freestanding compile the core for the Sticky and list any
#                           symbols it would need from the host at load time
#
# The loadable app (make, via ../sdk/mk/app.mk) follows once sticky_api v1
# (drawing/input) is decided; see ../sdk/dev-notes/plans/app-platform-v1.md.

SDK_DIR   ?= ../sdk
TOOLCHAIN ?= $(HOME)/.platformio/packages/toolchain-xtensa-esp-elf/bin
XCC       := $(TOOLCHAIN)/xtensa-esp32s3-elf-gcc
XNM       := $(TOOLCHAIN)/xtensa-esp32s3-elf-nm

CORE := src/notes_core.c

test: build/test_notes_core
	./build/test_notes_core

build/test_notes_core: test/test_notes_core.c $(CORE) src/notes_core.h
	@mkdir -p build
	cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g -o $@ test/test_notes_core.c $(CORE)

check-freestanding: $(CORE) src/notes_core.h
	@mkdir -p build
	$(XCC) -Os -mlongcalls -fPIC -ffreestanding -Wall -Wextra -Werror -c $(CORE) -o build/notes_core.xtensa.o
	@undef=$$($(XNM) -u build/notes_core.xtensa.o); \
	if [ -n "$$undef" ]; then echo "core needs host symbols:"; echo "$$undef"; exit 1; \
	else echo "notes_core: freestanding, no external symbols"; fi

clean:
	rm -rf build

.PHONY: test check-freestanding clean
