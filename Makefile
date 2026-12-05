# app-notes
#
#   make                    build the loadable app: build/notes.app.elf
#   make install SLOT=2     write it to the Sticky (apps slot 2)
#   make APP_LANG=en        English UI (default: German)
#   make test               host-side unit tests (Markdown core, old list core)
#   make check-symbols      fail if the app needs symbols the host does not provide

APP     := notes
SRCS    := src/main.c src/md.c
SDK_UI  := 1
SLOT    ?= 2
SDK_DIR ?= ../sdk
include $(SDK_DIR)/mk/app.mk

HOSTCC := cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g

test: build/test_md build/test_notes_core
	./build/test_md
	./build/test_notes_core

build/test_md: test/test_md.c src/md.c src/md.h
	@mkdir -p build
	$(HOSTCC) -o $@ test/test_md.c src/md.c

build/test_notes_core: test/test_notes_core.c src/notes_core.c src/notes_core.h
	@mkdir -p build
	$(HOSTCC) -o $@ test/test_notes_core.c src/notes_core.c

.PHONY: test
