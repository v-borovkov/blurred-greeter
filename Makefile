VERSION ?= 0.1.0
CC ?= gcc
PKG_CONFIG ?= pkg-config

PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
DATADIR ?= $(PREFIX)/share/blurred_greeter

CFLAGS ?= -O2 -Wall -Wextra -std=c17
CPPFLAGS += -D_GNU_SOURCE -DDATADIR=\"$(DATADIR)\"

PKGS := gtk4 gtk4-layer-shell-0 gio-unix-2.0
PKG_CFLAGS := $(shell $(PKG_CONFIG) --cflags $(PKGS))
PKG_LIBS := $(shell $(PKG_CONFIG) --libs $(PKGS)) -lm

TARGET := blurred_greeter
SRCS := src/main.c \
        src/greeter_ui.c \
        src/greetd_ipc.c \
        src/squircle.c \
        src/blurred_theme.c

OBJS := $(SRCS:src/%.c=build/%.o)

.PHONY: all sanitize test install uninstall clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $^ $(PKG_LIBS)

build/%.o: src/%.c src/greeter.h src/blurred_theme.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CPPFLAGS) $(PKG_CFLAGS) -c $< -o $@

install: $(TARGET)
	install -Dm755 $(TARGET) $(DESTDIR)$(BINDIR)/$(TARGET)
	install -Dm644 src/greeter.css $(DESTDIR)$(DATADIR)/greeter.css

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/$(TARGET)
	rm -f $(DESTDIR)$(DATADIR)/greeter.css

clean:
	rm -rf build $(TARGET) $(TEST_TARGET)

TEST_TARGET := test_greeter
TEST_SRCS := tests/test_main.c src/greeter_ui.c src/greetd_ipc.c src/squircle.c src/blurred_theme.c

$(TEST_TARGET): $(TEST_SRCS) src/greeter.h src/blurred_theme.h
	$(CC) $(CFLAGS) $(CPPFLAGS) $(PKG_CFLAGS) -o $@ $(TEST_SRCS) $(PKG_LIBS)

sanitize:
	$(MAKE) CFLAGS="-O1 -g -std=c17 -Wall -Wextra -fsanitize=address,undefined -fno-omit-frame-pointer" LDFLAGS="-fsanitize=address,undefined" clean $(TARGET) $(TEST_TARGET)

test: $(TEST_TARGET)
	@if command -v xvfb-run >/dev/null 2>&1; then \
		GTK_A11Y=none LSAN_OPTIONS=suppressions=tests/lsan.supp G_SLICE=always-malloc xvfb-run -a ./$(TEST_TARGET) --verbose; \
	else \
		GTK_A11Y=none LSAN_OPTIONS=suppressions=tests/lsan.supp G_SLICE=always-malloc ./$(TEST_TARGET) --verbose; \
	fi
