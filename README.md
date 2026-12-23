# cef-pdf-printer

![cef-pdf-printer icon](data/cef-pdf-printer.png)

**Version 0.1.0 (2026.12)** · MIT License

Standalone console utility that prints HTML documents and web pages to **A4 PDF** using the **Chromium Embedded Framework (CEF)**.

---

## Features

* **Fully self-contained:** the executable is installed together with every CEF library and Chromium resource (`libcef.so`, `icudtl.dat`, `v8_context_snapshot.bin`, `locales/`) into a single directory (`/opt/cef-pdf-printer/`), no browser required at runtime.
* **Fixed A4 sheet (`210 × 297 mm`):** third-party CSS `@page size` rules are ignored, the standard sheet size is always used.
* **Margins in millimeters:** the command line accepts millimeters and converts them to the inches expected by the CEF print API. Default: **25.4 mm (1 inch)** on all four sides.
* **Smart headers from page metadata:**
  * reads `author`, `title` and `published` from HTML meta tags (`<title>`, `<meta name="author">`, `<meta name="published">` / `<meta name="date">` / `<time datetime>`),
  * **page 1:** header hidden, page number centered at the bottom,
  * **page 2+:** header centered in the form **`author, TITLE (published)`**, footer shows the page number.

---

## Repository structure

```text
cef-pdf-printer/
├── .gitignore                   # Build artifact exclusions
├── CMakeLists.txt               # C++ build, CEF linkage, install rules, tests
├── LICENSE                      # MIT license text
├── Makefile                     # Convenience targets: build, test, install
├── MANUAL.md                    # Complete manual for every CLI option
├── README.md                    # This file
├── src/
│   ├── core.h                   # CEF-independent core: options and helpers
│   ├── core.cpp                 # Implementation of the core helpers
│   └── main.cpp                 # CEF bootstrap and browser client
├── tests/
│   ├── test_core.cpp            # Unit test suite for the core module
│   ├── integration_test.sh      # End-to-end CLI and PDF rendering tests
│   └── fixtures/
│       └── sample.html          # Two-page fixture document with metadata
└── data/
    ├── cef-pdf-printer.1        # System manual page (man cef-pdf-printer)
    ├── cef-pdf-printer.png      # Raster icon (256 × 256, used in the docs)
    └── cef-pdf-printer.svg      # Flat vector icon
```

---

## Requirements

A C++20 compiler, CMake and Ninja:

```bash
# Arch Linux
sudo pacman -S --needed cmake ninja

# Debian / Ubuntu
sudo apt install cmake ninja-build g++

# Fedora
sudo dnf install cmake ninja-build gcc-c++
```

`pdftotext` and `pdfinfo` from `poppler` are optional and only needed for the integration tests:

```bash
# Arch Linux
sudo pacman -S --needed poppler

# Debian / Ubuntu
sudo apt install poppler-utils

# Fedora
sudo dnf install poppler-utils
```

---

## Building the binary

1. **Download and extract a CEF binary distribution:**

   ```bash
   CEF_VER="158.0.7+g8900448+chromium-158.0.8127.108"
   curl -fL -o /tmp/cef.tar.bz2 \
     "https://cef-builds.spotifycdn.com/cef_binary_${CEF_VER//+/%2B}_linux64_minimal.tar.bz2"
   tar -xjf /tmp/cef.tar.bz2 -C /opt
   ```

2. **Configure and build:**

   ```bash
   cmake -S . -B build -G Ninja \
     -DCMAKE_BUILD_TYPE=Release \
     -DCEF_ROOT="/opt/cef_binary_${CEF_VER}_linux64_minimal"
   cmake --build build
   ```

   The executable is created at `build/cef-pdf-printer`. The build symlinks
   the CEF libraries and resources next to it, so it can be run directly from
   `build/`. The equivalent shortcut is `make build` (with `CEF_ROOT` pointing
   to the extracted CEF directory, default `/usr/lib/cef`).

---

## Installing

```bash
sudo make install          # = sudo cmake --install build
```

Installs the following files (nothing else):

| Path                                                                              | Content                                                 |
| :---                                                                              | :---                                                    |
| `/opt/cef-pdf-printer/cef-pdf-printer`                                            | the executable (stripped)                               |
| `/opt/cef-pdf-printer/libcef.so`                                                  | Chromium Embedded Framework library (stripped, ~285 MB) |
| `/opt/cef-pdf-printer/icudtl.dat`, `v8_context_snapshot.bin`, `*.pak`, `locales/` | Chromium resources                                      |
| `/opt/cef-pdf-printer/LICENSE_CEF`                                                | CEF copyright notice (BSD 3-Clause)                     |
| `/usr/local/bin/cef-pdf-printer`                                                  | symlink to the executable                               |
| `/usr/share/man/man1/cef-pdf-printer.1`                                           | manual page (`man cef-pdf-printer`)                     |

Notes:

* `libcef.so` is stripped during installation — about **285 MB** instead of the **~1.5 GB** unstripped library from the CEF distribution; the stripped library is fully functional.
* A staged install into another root is supported: `DESTDIR=/tmp/stage cmake --install build`.

Uninstall:

```bash
sudo make uninstall
```

---

## Usage

```bash
cef-pdf-printer <URL_or_path.html> [output.pdf] [options]
```

### Examples

```bash
# Standard print (A4, 25.4 mm margins on all sides)
cef-pdf-printer ./article.html ./article.pdf

# Landscape A4
cef-pdf-printer ./report.html ./report.pdf --landscape

# Equal custom margins of 15 mm
cef-pdf-printer ./document.html ./document.pdf --margin 15

# Individual margins: 20 mm top and bottom, 30 mm left, 15 mm right
cef-pdf-printer ./document.html ./document.pdf \
  --margin-top 20 --margin-bottom 20 --margin-left 30 --margin-right 15

# Custom margins and the header shown on the first page as well
cef-pdf-printer ./document.html ./document.pdf --margin 10 --show-first-header

# Print without margins and without headers/footers
cef-pdf-printer ./poster.html ./poster.pdf --no-margins --no-header-footer
```

The full option reference lives in [`MANUAL.md`](MANUAL.md) and in
`man cef-pdf-printer` after installation.

---

## Testing

```bash
make test
```

* **Unit tests** (`tests/test_core.cpp`) cover the whole core module: path derivation, millimeter parsing, HTML escaping, URI decoding, template
  building, metadata parsing, command line parsing and the usage text.
* **Integration tests** (`tests/integration_test.sh`) exercise the real binary: CLI error handling, A4 page size, millimeter margins measured from the rendered PDF, header/footer behavior on both pages, landscape mode and custom templates.

The tests are registered with CTest:

```bash
ctest --test-dir build --output-on-failure
```

---

## Documentation

* [`MANUAL.md`](MANUAL.md) — complete manual for every option of the binary
* `man cef-pdf-printer` — system manual page

---

## Third-party software

The renderer is provided by the **Chromium Embedded Framework (CEF)**:

* CEF sources: <https://github.com/chromiumembeddedframework/cef>
* CEF license (BSD 3-Clause): <https://github.com/chromiumembeddedframework/cef/blob/master/LICENSE.txt>
* Prebuilt CEF binaries used by the build: <https://cef-builds.spotifycdn.com/>

CEF is distributed under the BSD 3-Clause license; it is not covered by this project's MIT license. The CEF copyright notice ships with every installation as `/opt/cef-pdf-printer/LICENSE_CEF`; distribution packages place it in the license directory of the operating system — `/usr/share/licenses/cef-pdf-printer/LICENSE_CEF` on Arch Linux and Fedora, `/usr/share/doc/cef-pdf-printer/copyright` on Debian.

---

## License

MIT — see [`LICENSE`](LICENSE).
