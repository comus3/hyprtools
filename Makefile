# hyprtools: small Hyprland helpers, in C (strict rules: strict.mk).
#   hyprev        Hyprland's events, one per line (for shell scripts)
#   ws-listener   workspace lists for waybar's custom/wsN modules
#   bar-peek      the bar over a fullscreen window on hover
#   make / make check / make install DEST=~/.local/state/hyprtools   (BUILD=dir for the objects)
HERE := $(dir $(realpath $(lastword $(MAKEFILE_LIST))))
include $(HERE)strict.mk

BUILD ?= $(HERE)build
DEST ?= $(HOME)/.local/state/hyprtools
CFLAGS := $(STRICT_CFLAGS) -I$(HERE)src -I$(HERE)tests $(shell pkg-config --cflags jansson)
LIBS := $(shell pkg-config --libs jansson)

MODULES := hypr wslist peek
PROGRAMS := hyprev ws-listener bar-peek
TESTS := test_hypr test_wslist test_peek

.PHONY: all check install clean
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

install: all
	install -D -m 755 -t $(DEST) $(PROGRAMS:%=$(BUILD)/%)

clean:
	rm -rf $(BUILD)
