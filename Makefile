CEF_ROOT ?= /usr/lib/cef
BUILD_DIR ?= build

.PHONY: all build test install uninstall clean

all: build

build:
	cmake -S . -B $(BUILD_DIR) -G Ninja -DCMAKE_BUILD_TYPE=Release -DCEF_ROOT=$(CEF_ROOT)
	cmake --build $(BUILD_DIR)

test: build
	ctest --test-dir $(BUILD_DIR) --output-on-failure

# Installs the executable, the CEF runtime with its license notice and the
# manual page; run with sudo: `sudo make install`.
install: build
	cmake --install $(BUILD_DIR)

# Removes everything `make install` created (run with sudo).
uninstall:
	rm -rf /opt/cef-pdf-printer \
	       /usr/local/bin/cef-pdf-printer \
	       /usr/share/man/man1/cef-pdf-printer.1

clean:
	rm -rf $(BUILD_DIR)
