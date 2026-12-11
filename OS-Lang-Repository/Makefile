CC ?= cc
CFLAGS ?= -std=c99 -O2 -Wall -Wextra -Wpedantic
PREFIX ?= /usr/local
BUILD_DIR ?= build

.PHONY: all clean install test

all: $(BUILD_DIR)/oslang

$(BUILD_DIR)/oslang: src/oslang.c src/runtime_template.inc
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ src/oslang.c

install: $(BUILD_DIR)/oslang
	install -d "$(DESTDIR)$(PREFIX)/bin"
	install -m 755 $(BUILD_DIR)/oslang "$(DESTDIR)$(PREFIX)/bin/oslang"

test:
	sh tests/run-tests.sh

clean:
	rm -rf $(BUILD_DIR)
