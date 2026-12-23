#!/usr/bin/env bash
# Integration test suite for the cef-pdf-printer binary.
#
# Exercises the real executable end to end: command line error handling,
# A4 page geometry, millimeter margins measured from the rendered PDF,
# header/footer behavior on both pages, orientation and custom templates.
#
# Exit codes:
#   0  all checks passed
#   1  at least one check failed
#   77 required tool is missing (reported to CTest as SKIP)

set -u

BINARY=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --binary) BINARY="$2"; shift 2 ;;
        *) echo "unknown argument: $1" >&2; exit 1 ;;
    esac
done

if [[ -z "$BINARY" || ! -x "$BINARY" ]]; then
    echo "SKIP: binary not found: $BINARY"
    exit 77
fi

for tool in pdfinfo pdftotext; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "SKIP: required tool not found: $tool"
        exit 77
    fi
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
FIXTURE="$SCRIPT_DIR/fixtures/sample.html"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/cef-pdf-printer-it.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

PASSED=0
FAILED=0

pass() {
    PASSED=$((PASSED + 1))
    echo "ok   - $1"
}

fail() {
    FAILED=$((FAILED + 1))
    echo "FAIL - $1"
}

check() {
    # check <description> <command...>
    local desc="$1"
    shift
    if "$@" >/dev/null 2>&1; then
        pass "$desc"
    else
        fail "$desc"
    fi
}

check_eq() {
    # check_eq <description> <actual> <expected>
    if [[ "$2" == "$3" ]]; then
        pass "$1"
    else
        fail "$1 (got: '$2', want: '$3')"
    fi
}

check_near() {
    # check_near <description> <actual> <expected> <tolerance>
    if awk -v a="$2" -v e="$3" -v t="$4" 'BEGIN {
        d = a - e; if (d < 0) d = -d; exit (d <= t ? 0 : 1)
    }'; then
        pass "$1"
    else
        fail "$1 (got: $2, want: $3 +/- $4)"
    fi
}

# Runs the printer, capturing stdout and stderr separately.
run_printer() {
    local stdout="$WORK/stdout.txt"
    local stderr="$WORK/stderr.txt"
    timeout 120 "$BINARY" "$@" >"$stdout" 2>"$stderr"
    PRINTER_RC=$?
    PRINTER_OUT="$(cat "$stdout")"
    PRINTER_ERR="$(cat "$stderr")"
}

page_count() {
    pdfinfo "$1" 2>/dev/null | awk '/^Pages:/ {print $2}'
}

page_size() {
    # Prints "<width> x <height>" in points.
    pdfinfo "$1" 2>/dev/null |
        sed -n 's/^Page size:[[:space:]]*\([0-9.]*\) x \([0-9.]*\).*/\1 x \2/p'
}

page_text() {
    pdftotext -f "$2" -l "$2" "$1" - 2>/dev/null
}

# Smallest x coordinate of any word on the page: the effective left margin.
left_edge() {
    pdftotext -bbox -f "$2" -l "$2" "$1" - 2>/dev/null |
        awk -F'"' '/<word/ {if (min == "" || $2 < min) min = $2} END {print min}'
}

# Smallest y coordinate of any word on the page: the effective top margin.
top_edge() {
    pdftotext -bbox -f "$2" -l "$2" "$1" - 2>/dev/null |
        awk -F'"' '/<word/ {if (min == "" || $4 < min) min = $4} END {print min}'
}

# Distance from the page margin to the top of the first glyph: the line box
# of the fixture's 12 pt serif font leaves a fixed gap above the x-height.
TOP_GAP_PT=15.5

# Effective top margin in points with the font line gap removed.
top_margin() {
    awk -v t="$(top_edge "$1" "$2")" -v g="$TOP_GAP_PT" 'BEGIN {print t - g}'
}

MM2PT() {
    awk -v mm="$1" 'BEGIN {print mm * 72 / 25.4}'
}

echo "== command line handling =="

run_printer
check_eq "no arguments exits with 1" "$PRINTER_RC" "1"
check "no arguments prints an error" grep -q "Error:" <<<"$PRINTER_OUT$PRINTER_ERR"

run_printer --help
check_eq "--help exits with 0" "$PRINTER_RC" "0"
check "--help prints usage" grep -q "Usage:" <<<"$PRINTER_OUT$PRINTER_ERR"

run_printer "$FIXTURE" --bogus-flag
check_eq "unknown flag exits with 1" "$PRINTER_RC" "1"
check "unknown flag reports the argument" grep -q -- "--bogus-flag" <<<"$PRINTER_OUT$PRINTER_ERR"

run_printer "$FIXTURE" --margin not-a-number
check_eq "invalid margin exits with 1" "$PRINTER_RC" "1"
check "invalid margin reports --margin" grep -q -- "--margin" <<<"$PRINTER_OUT$PRINTER_ERR"

run_printer "$WORK/does-not-exist.html"
check_eq "missing input exits with 1" "$PRINTER_RC" "1"
check "missing input reports the path" grep -q "does-not-exist.html" <<<"$PRINTER_OUT$PRINTER_ERR"

run_printer "$FIXTURE" --margin 200
check_eq "oversized margins exit with 1" "$PRINTER_RC" "1"
check "oversized margins are explained" grep -q "297 mm" <<<"$PRINTER_OUT$PRINTER_ERR"

echo "== failure exit codes =="

run_printer "file://$WORK/does-not-exist.html"
check_eq "missing input URL exits with 1" "$PRINTER_RC" "1"
check "missing input URL reports the load error" \
    grep -q "Page load error" <<<"$PRINTER_ERR"

run_printer "$FIXTURE" "$WORK/no-such-dir/out.pdf"
check_eq "unwritable output path exits with 1" "$PRINTER_RC" "1"
check "unwritable output path reports the write error" \
    grep -q "Failed to save PDF" <<<"$PRINTER_ERR"

echo "== default rendering =="

DEFAULT_PDF="$WORK/default.pdf"
run_printer "$FIXTURE" "$DEFAULT_PDF"
check_eq "default run exits with 0" "$PRINTER_RC" "0"
check "default run reports the output path" grep -q "PDF saved:" <<<"$PRINTER_OUT"
check "stack smashing is not triggered" \
    bash -c '! grep -q "stack smashing" <<<"$1"' _ "$PRINTER_ERR"
check_eq "default output has 2 pages" "$(page_count "$DEFAULT_PDF")" "2"
check_eq "default output is A4 portrait" "$(page_size "$DEFAULT_PDF")" "595.92 x 841.92"

# Default margins: 25.4 mm = 72 pt on every side. Words sit exactly on the
# content box edge; allow a small tolerance for font side bearings.
check_near "default left margin is 25.4 mm" "$(left_edge "$DEFAULT_PDF" 1)" \
    "$(MM2PT 25.4)" "2"
check_near "default top margin is 25.4 mm" "$(top_margin "$DEFAULT_PDF" 1)" \
    "$(MM2PT 25.4)" "3"

P1="$(page_text "$DEFAULT_PDF" 1)"
P2="$(page_text "$DEFAULT_PDF" 2)"
check "page 1 hides the metadata header" \
    bash -c '! grep -q "John Doe" <<<"$1"' _ "$P1"
check "page 2 shows the author" grep -q "John Doe" <<<"$P2"
check "page 2 shows the uppercased title" grep -q "QUARTERLY REPORT" <<<"$P2"
check "page 2 shows the publication date" grep -q "(2026-12-22)" <<<"$P2"
check "page 1 footer counts the pages" grep -q "PAGE 1 OF 2" <<<"$P1"
check "page 2 footer counts the pages" grep -q "PAGE 2 OF 2" <<<"$P2"
check "page 1 body text is rendered" grep -q "Introduction" <<<"$P1"
check "page 2 body text is rendered" grep -q "Details" <<<"$P2"
check "author stays out of the body text" \
    bash -c '! grep -q "John Doe" <<<"$(printf "%s" "$1" | tail -n +3)"' _ "$P1"

echo "== derived output path =="

cp "$FIXTURE" "$WORK/derived.html"
run_printer "$WORK/derived.html"
check_eq "derived output run exits with 0" "$PRINTER_RC" "0"
check_eq "output path is derived from the input" \
    "$(page_count "$WORK/derived.pdf" 2>/dev/null)" "2"

echo "== orientation =="

LANDSCAPE_PDF="$WORK/landscape.pdf"
run_printer "$FIXTURE" "$LANDSCAPE_PDF" --landscape
check_eq "landscape run exits with 0" "$PRINTER_RC" "0"
check_eq "landscape output is A4 landscape" "$(page_size "$LANDSCAPE_PDF")" \
    "841.92 x 595.92"

PORTRAIT_PDF="$WORK/portrait.pdf"
run_printer "$FIXTURE" "$PORTRAIT_PDF" --portrait
check_eq "explicit portrait keeps A4 portrait" "$(page_size "$PORTRAIT_PDF")" \
    "595.92 x 841.92"

echo "== margins =="

MARGIN_PDF="$WORK/margin15.pdf"
run_printer "$FIXTURE" "$MARGIN_PDF" --margin 15
check_eq "uniform margin run exits with 0" "$PRINTER_RC" "0"
check_near "uniform 15 mm margin on the left" "$(left_edge "$MARGIN_PDF" 1)" \
    "$(MM2PT 15)" "2"
check_near "uniform 15 mm margin on the top" "$(top_margin "$MARGIN_PDF" 1)" \
    "$(MM2PT 15)" "3"

SIDE_PDF="$WORK/sides.pdf"
run_printer "$FIXTURE" "$SIDE_PDF" \
    --margin-top 40 --margin-bottom 20 --margin-left 30 --margin-right 10
check_eq "per-side margin run exits with 0" "$PRINTER_RC" "0"
check_near "per-side left margin is 30 mm" "$(left_edge "$SIDE_PDF" 1)" \
    "$(MM2PT 30)" "2"
check_near "per-side top margin is 40 mm" "$(top_margin "$SIDE_PDF" 1)" \
    "$(MM2PT 40)" "3"

OVERRIDE_PDF="$WORK/override.pdf"
run_printer "$FIXTURE" "$OVERRIDE_PDF" --margin 15 --margin-top 40
check_eq "margin override run exits with 0" "$PRINTER_RC" "0"
check_near "--margin-top overrides --margin" "$(top_margin "$OVERRIDE_PDF" 1)" \
    "$(MM2PT 40)" "3"
check_near "--margin still sets the left side" "$(left_edge "$OVERRIDE_PDF" 1)" \
    "$(MM2PT 15)" "2"

ZERO_PDF="$WORK/zero.pdf"
run_printer "$FIXTURE" "$ZERO_PDF" --no-margins
check_eq "no-margins run exits with 0" "$PRINTER_RC" "0"
check_near "no-margins removes the left margin" "$(left_edge "$ZERO_PDF" 1)" \
    "0" "4"

echo "== headers and footers =="

SHOW_FIRST_PDF="$WORK/show-first.pdf"
run_printer "$FIXTURE" "$SHOW_FIRST_PDF" --show-first-header
check_eq "show-first-header run exits with 0" "$PRINTER_RC" "0"
check "header is visible on page 1" \
    grep -q "John Doe" <<<"$(page_text "$SHOW_FIRST_PDF" 1)"
check "header is visible on page 2" \
    grep -q "John Doe" <<<"$(page_text "$SHOW_FIRST_PDF" 2)"

NO_HF_PDF="$WORK/no-header-footer.pdf"
run_printer "$FIXTURE" "$NO_HF_PDF" --no-header-footer
check_eq "no-header-footer run exits with 0" "$PRINTER_RC" "0"
P1="$(page_text "$NO_HF_PDF" 1)"
P2="$(page_text "$NO_HF_PDF" 2)"
check "no header on page 1" bash -c '! grep -q "John Doe" <<<"$1"' _ "$P1"
check "no header on page 2" bash -c '! grep -q "John Doe" <<<"$1"' _ "$P2"
check "no footer counter on page 1" \
    bash -c '! grep -q "PAGE 1 OF" <<<"$1"' _ "$P1"
check "no footer counter on page 2" \
    bash -c '! grep -q "PAGE 2 OF" <<<"$1"' _ "$P2"

CUSTOM_PDF="$WORK/custom.pdf"
run_printer "$FIXTURE" "$CUSTOM_PDF" \
    --header '<div>CUSTOM_HEADER {{title}}</div>' \
    --footer '<div>CUSTOM_FOOTER</div>'
check_eq "custom templates run exits with 0" "$PRINTER_RC" "0"
P1="$(page_text "$CUSTOM_PDF" 1)"
P2="$(page_text "$CUSTOM_PDF" 2)"
check "custom header renders on page 1" grep -q "CUSTOM_HEADER" <<<"$P1"
check "custom header renders on page 2" grep -q "CUSTOM_HEADER" <<<"$P2"
check "custom header substitutes the title" \
    grep -q "CUSTOM_HEADER Quarterly Report" <<<"$P1"
check "custom footer renders on page 1" grep -q "CUSTOM_FOOTER" <<<"$P1"
check "custom footer renders on page 2" grep -q "CUSTOM_FOOTER" <<<"$P2"

echo
echo "passed: $PASSED, failed: $FAILED"
if [[ "$FAILED" -gt 0 ]]; then
    exit 1
fi
exit 0
