# `cef-pdf-printer` — Complete Manual

![cef-pdf-printer icon](data/cef-pdf-printer.png)

**Version 0.1.0 (2026.12)** · MIT License

This manual documents every option of the `cef-pdf-printer` binary. The same information is available after installation through `man cef-pdf-printer`.

---

## 1. Synopsis

```bash
cef-pdf-printer <URL_or_path.html> [output.pdf] [options]
```

The utility renders a local HTML file or a remote web page with the Chromium Embedded Framework and writes the result to a fixed-format **A4 (210 × 297 mm)** PDF.

**Exit codes**

| Code | Meaning                                                                                              |
| :--- | :---                                                                                                 |
| `0`  | The PDF was written successfully, or help was requested                                              |
| `1`  | Invalid command line, missing input file, page load error, PDF write failure or initialization error |

---

## 2. Positional arguments

### `<URL_or_path.html>` (required)

The document to print. Accepts:

* a local path — `./article.html`, `/home/user/doc.html`;
* a `file://` URL — `file:///home/user/doc.html`;
* an `http(s)://` URL — printed from the network.

A local path that does not exist terminates the program with `Error: input file not found: <path>` and exit code `1`.

### `[output.pdf]` (optional)

Destination of the rendered PDF. When omitted:

| Input                      | Derived output                                       |
| :---                       | :---                                                 |
| `./article.html`           | `./article.pdf` (same directory, extension replaced) |
| `./report` (no extension)  | `./report.pdf`                                       |
| `https://example.com/page` | `./output.pdf` in the current directory              |

---

## 3. Orientation

| Option        | Description                              |
| :---          | :---                                     |
| `--portrait`  | Portrait A4 — **210 × 297 mm** (default) |
| `--landscape` | Landscape A4 — **297 × 210 mm**          |

The sheet size is fixed: third-party CSS `@page size` rules in the document are overridden by the utility's own `@page` rule, so the output is always A4.

---

## 4. Page margins

All margin options take a value in **millimeters**. Internally the value is converted to inches (`mm / 25.4`) because the CEF print API (`CefPdfPrintSettings`) expects inches.

| Option                 | Description                     | Default |
| :---                   | :---                            | :---    |
| `--margin <mm>`        | Equal margins on all four sides | —       |
| `--margin-top <mm>`    | Top margin                      | `25.4`  |
| `--margin-bottom <mm>` | Bottom margin                   | `25.4`  |
| `--margin-left <mm>`   | Left margin                     | `25.4`  |
| `--margin-right <mm>`  | Right margin                    | `25.4`  |
| `--no-margins`         | Zero margins on every side      | —       |

**Defaults: 25.4 mm (1 inch) on all four sides.**

Rules:

* `--margin` sets all four sides; a later `--margin-top`/`--margin-bottom`/
  `--margin-left`/`--margin-right` overrides the corresponding side.
* Values must be non-negative finite numbers. Trailing units or whitespace (`15mm`, ` 15`) are rejected with `Error: invalid value for --margin…`.
* The vertical margins must sum to less than **297 mm** and the horizontal margins to less than **210 mm**, otherwise the printable area would be empty:
  `Error: top and bottom margins must sum to less than 297 mm`.
* `--no-margins` is applied when it appears; a subsequent `--margin …` sets the margins again.

### Examples of custom margins

```bash
# Equal margins of 15 mm on every side
cef-pdf-printer ./document.html ./document.pdf --margin 15

# Individual margins: 20 mm top and bottom, 30 mm left, 15 mm right
cef-pdf-printer ./document.html ./document.pdf \
  --margin-top 20 --margin-bottom 20 --margin-left 30 --margin-right 15

# Wide binding edge on the left, small margins elsewhere
cef-pdf-printer ./document.html ./document.pdf \
  --margin 15 --margin-left 30

# Large top margin, default (25.4 mm) everywhere else
cef-pdf-printer ./document.html ./document.pdf --margin-top 40

# No margins at all (full-bleed poster)
cef-pdf-printer ./poster.html ./poster.pdf --no-margins

# Small margins plus the header on the first page
cef-pdf-printer ./document.html ./document.pdf --margin 10 --show-first-header
```

---

## 5. Headers and footers

### Default behavior

The default header and footer are implemented with CSS `@page` margin boxes injected into the loaded document:

* **Page 1:** no header; the footer reads `PAGE 1 OF n`.
* **Page 2 and later:** centered header `author, TITLE (published)` (title in upper case); the footer reads `PAGE 2 OF n`, `PAGE 3 OF n`, …

The metadata comes from the document itself (see section 7).

| Option                | Description                                                               |
| :---                  | :---                                                                      |
| `--show-first-header` | Also show the default header on the first page                            |
| `--no-header-footer`  | Disable the header and the footer completely (no header, no page counter) |
| `--header "<HTML>"`   | Custom HTML header template                                               |
| `--footer "<HTML>"`   | Custom HTML footer template                                               |

### Custom templates

`--header` and `--footer` accept an HTML fragment with the placeholders:

| Placeholder | Replaced with |
| :--- | :--- |
| `{{author}}` | Document author (HTML-escaped) |
| `{{title}}` | Document title (HTML-escaped) |
| `{{published}}` | Publication date (HTML-escaped) |

Important properties of custom templates:

* they are rendered by CEF on **every** printed page, including the first;
* `--show-first-header` affects only the **default** header — the first-page hiding is implemented with `@page :first` and does not apply to CEF
  templates;
* specifying `--header` or `--footer` re-enables headers/footers if `--no-header-footer` was given earlier on the command line;
* if only one of the two is custom, the other side keeps the default CSS-based rendering.

### Examples

```bash
# Header with metadata on every page, custom footer
cef-pdf-printer ./report.html ./report.pdf \
  --header '<div>{{author}} — {{title}} ({{published}})</div>' \
  --footer '<div>Confidential</div>'

# Only a custom footer; header stays default (hidden on page 1)
cef-pdf-printer ./report.html ./report.pdf --footer '<div>Page footer</div>'

# Plain text print without any headers or footers
cef-pdf-printer ./article.html ./article.pdf --no-header-footer
```

---

## 6. Help

```bash
cef-pdf-printer --help
cef-pdf-printer -h
```

Prints the usage summary (sheet format, default margins, all options) and exits with code `0`. `--help` is recognized anywhere on the command line and takes precedence over other validation.

---

## 7. Document metadata

The default header line is assembled from the following sources, probed in the loaded page:

| Field       | Sources (in order of precedence)                                                                                                                  |
| :---        | :---                                                                                                                                              |
| `title`     | `<title>`, `meta[name=title]`, `meta[property=og:title]`, first `<h1>`                                                                            |
| `author`    | `meta[name=author]`, `meta[property=article:author]`, `meta[name=dc.creator]`, `meta[name=creator]`                                               |
| `published` | `meta[name=published]`, `meta[name=date]`, `meta[property=article:published_time]`, `meta[name=pubdate]`, `meta[name=dc.date]`, `<time datetime>` |

Recommended markup:

```html
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <title>Architecture Technical Report</title>
    <meta name="author" content="Jane Doe">
    <meta name="published" content="2026-12-22">
</head>
<body>
    <h1>Introduction</h1>
    <p>…</p>
</body>
</html>
```

Result: page 2 shows `Jane Doe, ARCHITECTURE TECHNICAL REPORT (2026-12-22)`.

---

## 8. Installed files

Installed by `sudo make install`:

| Path                                                                              | Content                                                 |
| :---                                                                              | :---                                                    |
| `/opt/cef-pdf-printer/cef-pdf-printer`                                            | The executable (stripped)                               |
| `/opt/cef-pdf-printer/libcef.so`                                                  | Chromium Embedded Framework library (stripped, ~285 MB) |
| `/opt/cef-pdf-printer/icudtl.dat`, `v8_context_snapshot.bin`, `*.pak`, `locales/` | Chromium resources                                      |
| `/opt/cef-pdf-printer/LICENSE_CEF`                                                | CEF copyright notice (BSD 3-Clause)                     |
| `/usr/local/bin/cef-pdf-printer`                                                  | Symlink to the executable                               |
| `/usr/share/man/man1/cef-pdf-printer.1`                                           | This manual (`man cef-pdf-printer`)                     |

**Runtime dependencies:** `glibc`, `gcc-libs`, `nss`, `libxcomposite`, `libxdamage`, `libxrandr`, `libxkbcommon`, `libxfixes`, `libxext`, `libx11`, `atk`, `pango`, `cairo`, `dbus`, `expat`, `alsa-lib`, `libdrm`, `libxslt`, `gtk3`.

**Optional tools** (for inspecting the output): `poppler` (`pdfinfo`, `pdftotext`), `qpdf`.

---

## 9. Uninstallation

```bash
sudo make uninstall
```

Removes `/opt/cef-pdf-printer`, the `/usr/local/bin/cef-pdf-printer` symlink and the manual page — everything `make install` created.

---

## 10. Troubleshooting

| Symptom                                                      | Cause and fix                                                                 |
| :---                                                         | :---                                                                          |
| `Error: the input document argument is required`             | No input given — pass a path or URL as the first argument                     |
| `Error: input file not found: …`                             | Typo in the path or the file is not readable                                  |
| `Error: invalid value for --margin …`                        | The value is not a non-negative number (e.g. `15mm`, `abc`)                   |
| `Error: top and bottom margins must sum to less than 297 mm` | Reduce `--margin-top`/`--margin-bottom`; same for left/right with 210 mm      |
| `Page load error (…)`: network or file error                 | The URL is unreachable or the file is malformed                               |
| `Failed to initialize CEF.`                                  | Missing CEF resources next to the binary — rerun `sudo make install`          |
| Header missing on every page                                 | The document has no metadata and no title; or `--no-header-footer` was passed |
| Custom `--header` visible on page 1                          | Expected: custom templates are rendered on all pages                          |

---

## See also

* [`README.md`](README.md) — features, build instructions and installation
* `man cef-pdf-printer` — system manual page
