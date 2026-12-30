CC ?= cc

CPPFLAGS ?=
XFT_CFLAGS ?= $(shell pkg-config --cflags xft 2>/dev/null || \
	printf '%s' '-I/usr/include/freetype2')
XFT_LIBS ?= $(shell pkg-config --libs xft 2>/dev/null || printf '%s' '-lXft')
ifneq ($(shell pkg-config --exists gdk-pixbuf-2.0 && echo yes),)
CPPFLAGS += -DAWM_SYSTEM_SVG $(shell pkg-config --cflags gdk-pixbuf-2.0)
LDLIBS += $(shell pkg-config --libs gdk-pixbuf-2.0)
endif
CPPFLAGS += $(shell pkg-config --cflags cairo glib-2.0)
CPPFLAGS += -D_POSIX_C_SOURCE=200809L -Iinclude -I. $(XFT_CFLAGS)

HARDEN_CPPFLAGS ?= -D_FORTIFY_SOURCE=2
HARDEN_CFLAGS ?= -fstack-protector-strong -fPIE
HARDEN_LDFLAGS ?= -pie -Wl,-z,relro,-z,now
CPPFLAGS += $(HARDEN_CPPFLAGS)

CFLAGS ?= -O2
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 \
          -Wundef -Wpointer-arith -Wstrict-prototypes -Wmissing-prototypes

LDFLAGS ?=
LDLIBS += $(shell pkg-config --libs cairo glib-2.0) -lXext -lm -lX11 -lXrandr -lXinerama $(XFT_LIBS) -lfontconfig -lXrender -lz -ldl

TARGET := antoniowm
SOURCES := src/popup.c src/popup_config.c src/popup_worker.c src/system_menu.c src/main.c src/x11.c src/events.c src/event_batch.c src/client.c src/client_index.c src/keyboard.c src/mouse.c \
           src/desktop.c src/ewmh.c src/hints.c src/stacking.c src/draw.c \
           src/decor.c src/clock.c src/taskbar.c src/menu.c \
           src/tray.c src/desktop_entries.c src/runtime_config.c src/icon.c \
           src/monitor.c src/autostart.c src/task_preview.c src/switcher.c
OBJECTS := $(patsubst src/%.c,build/%.o,$(SOURCES))
DEPENDENCIES := $(OBJECTS:.o=.d)
TEST_CLIENT := tests/awm-test-client
TEST_EWMH := tests/awm-ewmh-request
TEST_PIXEL := tests/awm-pixel-probe
TEST_CLIPBOARD := tests/awm-clipboard-helper
TEST_DESKTOP_ENTRIES := tests/awm-desktop-entries-test
TEST_TRAY := tests/awm-tray-client

.PHONY: all clean debug check test-client smoke audit-smoke multimonitor-smoke \
	screenshot-smoke desktop-entries-smoke panel-menu-smoke systray-smoke \
	autostart-smoke task-preview-smoke

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CC) $(HARDEN_CFLAGS) $(HARDEN_LDFLAGS) $(LDFLAGS) -o $@ $(OBJECTS) $(LDLIBS)

build/%.o: src/%.c include/wm.h config.h
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(HARDEN_CFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

debug:
	$(MAKE) clean
	$(MAKE) HARDEN_CPPFLAGS= CFLAGS="-O0 -g3 -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 -Wundef -Wpointer-arith -Wstrict-prototypes -Wmissing-prototypes" all

check:
	$(MAKE) clean
	$(MAKE) CFLAGS="-O2 -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 -Wundef -Wpointer-arith -Wstrict-prototypes -Wmissing-prototypes -Werror" all

test-client: $(TEST_CLIENT) $(TEST_EWMH) $(TEST_PIXEL) $(TEST_CLIPBOARD) \
	$(TEST_DESKTOP_ENTRIES) $(TEST_TRAY)

$(TEST_CLIENT): tests/test_client.c
	$(CC) $(CPPFLAGS) $(HARDEN_CFLAGS) $(CFLAGS) $(HARDEN_LDFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)

$(TEST_EWMH): tests/ewmh_request.c
	$(CC) $(CPPFLAGS) $(HARDEN_CFLAGS) $(CFLAGS) $(HARDEN_LDFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)

$(TEST_PIXEL): tests/pixel_probe.c
	$(CC) $(CPPFLAGS) $(HARDEN_CFLAGS) $(CFLAGS) $(HARDEN_LDFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)

$(TEST_CLIPBOARD): tests/clipboard_helper.c
	$(CC) $(CPPFLAGS) $(HARDEN_CFLAGS) $(CFLAGS) $(HARDEN_LDFLAGS) $(LDFLAGS) -o $@ $< -lX11

$(TEST_DESKTOP_ENTRIES): tests/desktop_entries_test.c src/desktop_entries.c
	$(CC) $(CPPFLAGS) $(HARDEN_CFLAGS) $(CFLAGS) $(HARDEN_LDFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(TEST_TRAY): tests/tray_client.c
	$(CC) $(CPPFLAGS) $(HARDEN_CFLAGS) $(CFLAGS) $(HARDEN_LDFLAGS) $(LDFLAGS) -o $@ $< -lX11

smoke: all test-client
	./tests/test_desktop_entries.sh
	./tests/smoke_xephyr.sh
	./tests/smoke_phase4_xephyr.sh
	./tests/smoke_taskbar_xephyr.sh
	./tests/smoke_multimonitor_resize_xephyr.sh
	./tests/smoke_screenshot_xephyr.sh
	./tests/smoke_panel_menu_xephyr.sh
	./tests/smoke_systray_xephyr.sh
	./tests/smoke_autostart_xephyr.sh
	./tests/smoke_task_preview_xephyr.sh

desktop-entries-smoke: $(TEST_DESKTOP_ENTRIES)
	./tests/test_desktop_entries.sh

panel-menu-smoke: all test-client
	./tests/smoke_panel_menu_xephyr.sh

multimonitor-smoke: all test-client
	./tests/smoke_multimonitor_resize_xephyr.sh

screenshot-smoke: all test-client
	./tests/smoke_screenshot_xephyr.sh

systray-smoke: all test-client
	./tests/smoke_systray_xephyr.sh

autostart-smoke: all test-client
	./tests/smoke_autostart_xephyr.sh

task-preview-smoke: all test-client
	./tests/smoke_task_preview_xephyr.sh

audit-smoke: all test-client
	./tests/audit_stress_xephyr.sh

clean:
	rm -rf build $(TARGET) $(TEST_CLIENT) $(TEST_EWMH) $(TEST_PIXEL) \
		$(TEST_CLIPBOARD) $(TEST_DESKTOP_ENTRIES) $(TEST_TRAY)

-include $(DEPENDENCIES)

.PHONY: config-icons-test
config-icons-test:
	@set -eu; test_dir=$$(mktemp -d /tmp/awm-config-icons.XXXXXX); \
	trap 'rm -rf "$$test_dir"' EXIT HUP INT TERM; \
	$(CC) $(CPPFLAGS) $(HARDEN_CFLAGS) $(CFLAGS) $(HARDEN_LDFLAGS) $(LDFLAGS) -o "$$test_dir/test" tests/config_icons_test.c src/runtime_config.c src/icon.c $(LDLIBS); \
	"$$test_dir/test"

.PHONY: switcher-smoke
switcher-smoke: all
	./tests/run_switcher.sh

.PHONY: csd-smoke
csd-smoke: all
	./tests/run_csd_moveresize.sh

.PHONY: destroyed-clients-smoke
destroyed-clients-smoke: all
	./tests/run_destroyed_clients.sh

.PHONY: popup-test popup-actions-test
popup-actions-test:
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror -o build/popup-actions tests/popup_actions.c src/system_menu.c $(LDLIBS)
	./build/popup-actions

popup-test: all test-client popup-actions-test
	./tests/popup_x11.sh
