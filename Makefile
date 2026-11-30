# hyprtools: small Hyprland helpers, in C (strict rules: strict.mk).
#   hyprev        Hyprland's events, one per line (for shell scripts)
#   ws-listener   workspace lists for waybar's custom/wsN modules
#   bar-peek      the bar over a fullscreen window on hover
#   make / make check / make install PREFIX=... / make install-flat DEST=dir   (BUILD=dir for the objects)
HERE := $(dir $(realpath $(lastword $(MAKEFILE_LIST))))
include $(HERE)strict.mk

BUILD ?= $(HERE)build
DEST ?= $(HOME)/.local/lib/hyprtools
PREFIX ?= /usr/local
DESTDIR ?=
LIBDIR := $(PREFIX)/lib/hyprtools
CFLAGS := $(STRICT_CFLAGS) -I$(HERE)src -I$(HERE)tests $(shell pkg-config --cflags jansson)
LIBS := $(shell pkg-config --libs jansson)

MODULES := hypr wslist peek
PROGRAMS := hyprev ws-listener bar-peek
TESTS := test_hypr test_wslist test_peek

.PHONY: all check install install-flat clean
all: $(PROGRAMS:%=$(BUILD)/%)

$(BUILD) $(BUILD)/san:
	mkdir -p $@

$(BUILD)/%.o: $(HERE)src/%.c $(wildcard $(HERE)src/*.h) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(PROGRAMS:%=$(BUILD)/%): $(BUILD)/%: $(BUILD)/%.o $(MODULES:%=$(BUILD)/%.o)
	$(CC) $(STRICT_LDFLAGS) $^ $(LIBS) -o $@

$(BUILD)/san/%.o: $(HERE)src/%.c $(wildcard $(HERE)src/*.h) | $(BUILD)/san
	$(CC) $(CFLAGS) $(SAN_FLAGS) -c $< -o $@
$(BUILD)/san/test_%: $(HERE)tests/test_%.c $(MODULES:%=$(BUILD)/san/%.o)
	$(CC) $(CFLAGS) $(SAN_FLAGS) $^ $(LIBS) -o $@

check: $(TESTS:%=$(BUILD)/san/%)
	@for t in $(TESTS); do nice $(BUILD)/san/$$t || exit 1; done

# System install (packagers): programs in $(PREFIX)/lib/hyprtools, links in $(PREFIX)/bin.
#   make install PREFIX=/usr DESTDIR="$$pkgdir"
install: all
	install -D -m 755 -t $(DESTDIR)$(LIBDIR) $(BUILD)/hyprev $(BUILD)/ws-listener $(BUILD)/bar-peek
	install -d $(DESTDIR)$(PREFIX)/bin
	for p in hyprev ws-listener bar-peek; do ln -sf ../lib/hyprtools/$$p $(DESTDIR)$(PREFIX)/bin/$$p; done
	install -D -m 644 $(HERE)LICENSE $(DESTDIR)$(PREFIX)/share/licenses/hyprtools/LICENSE
	install -D -m 644 -t $(DESTDIR)$(PREFIX)/share/doc/hyprtools $(HERE)README.md
	cp -r $(HERE)examples $(DESTDIR)$(PREFIX)/share/doc/hyprtools/

# Everything in one directory of your choice (a home directory install).
#   make install-flat DEST=~/.local/lib/hyprtools
install-flat: all
	install -D -m 755 -t $(DEST) $(BUILD)/hyprev $(BUILD)/ws-listener $(BUILD)/bar-peek

clean:
	rm -rf $(BUILD)
