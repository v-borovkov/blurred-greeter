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

.PHONY: all install uninstall clean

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
	rm -rf build $(TARGET)
