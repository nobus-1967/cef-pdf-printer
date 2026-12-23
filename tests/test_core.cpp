/**
 * @file test_core.cpp
 * @brief Unit test suite for the CEF-independent core helpers.
 *
 * The suite covers every public symbol of core.h: output path derivation,
 * millimeter parsing, HTML escaping, URI decoding, substring replacement,
 * header/footer template building, metadata message parsing, command line
 * parsing and the usage text.
 */

#include "core.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <type_traits>
#include <vector>

namespace {

int g_checks = 0;
int g_failures = 0;
std::string g_current_test;

/**
 * @brief Converts an expectation value to a printable representation.
 *
 * @param value value observed or expected by an assertion.
 * @return textual representation of the value.
 */
template <typename T>
std::string Describe(const T& value) {
    using U = std::decay_t<T>;
    if constexpr (std::is_same_v<U, std::string>) {
        return value;
    } else if constexpr (std::is_same_v<U, const char*> || std::is_same_v<U, char*>) {
        return value == nullptr ? std::string("(null)") : std::string(value);
    } else if constexpr (std::is_array_v<U>) {
        return std::string(value);
    } else if constexpr (std::is_arithmetic_v<U>) {
        return std::to_string(value);
    } else {
        return "<unprintable>";
    }
}

/**
 * @brief Records a failed expectation with its source location.
 *
 * @param file source file of the check.
 * @param line source line of the check.
 * @param expression textual form of the failed expression.
 * @param detail observed values that did not match.
 */
void RecordFailure(const char* file, int line, const std::string& expression,
                   const std::string& detail) {
    ++g_failures;
    std::printf("FAIL [%s] %s:%d %s %s\n", g_current_test.c_str(), file, line,
                expression.c_str(), detail.c_str());
}

/**
 * @brief Runs a single named test case and tracks its failures.
 *
 * @param name human-readable test name.
 * @param body callable implementing the test case.
 */
void RunTest(const std::string& name, void (*body)()) {
    g_current_test = name;
    body();
}

/**
 * @brief Helper that owns a mutable `argv` array for ParseArguments.
 */
struct Argv {
    /** Storage of the argument strings. */
    std::vector<std::string> storage;

    /** Pointers passed to the parser. */
    std::vector<char*> pointers;

    /**
     * @brief Builds the argument vector from an initializer list.
     *
     * @param args arguments including the program name at index 0.
     */
    explicit Argv(std::initializer_list<std::string> args) : storage(args) {
        for (std::string& item : storage) {
            pointers.push_back(item.data());
        }
    }

    /**
     * @brief Returns the argument count.
     *
     * @return number of arguments.
     */
    int argc() const { return static_cast<int>(storage.size()); }

    /**
     * @brief Returns the mutable argument vector.
     *
     * @return pointer to the first argument.
     */
    char** argv() { return pointers.data(); }
};

#define EXPECT_TRUE(expr)                                                        \
    do {                                                                         \
        ++g_checks;                                                              \
        if (!(expr)) {                                                           \
            RecordFailure(__FILE__, __LINE__, "expected true", #expr);           \
        }                                                                        \
    } while (0)

#define EXPECT_FALSE(expr)                                                       \
    do {                                                                         \
        ++g_checks;                                                              \
        if (expr) {                                                              \
            RecordFailure(__FILE__, __LINE__, "expected false", #expr);          \
        }                                                                        \
    } while (0)

#define EXPECT_EQ(actual, expected)                                              \
    do {                                                                         \
        ++g_checks;                                                              \
        const auto& actual_value = (actual);                                     \
        const auto& expected_value = (expected);                                 \
        if (!(actual_value == expected_value)) {                                 \
            RecordFailure(__FILE__, __LINE__, #actual " == " #expected,          \
                          " got: <" + Describe(actual_value) +                   \
                              "> want: <" + Describe(expected_value) + ">");     \
        }                                                                        \
    } while (0)

#define EXPECT_NEAR(actual, expected, tolerance)                                 \
    do {                                                                         \
        ++g_checks;                                                              \
        double actual_value = (actual);                                          \
        double expected_value = (expected);                                      \
        if (std::fabs(actual_value - expected_value) > (tolerance)) {            \
            std::string detail = " got: <" + std::to_string(actual_value) +      \
                                 "> want: <" + std::to_string(expected_value) +  \
                                 ">";                                            \
            RecordFailure(__FILE__, __LINE__, #actual " ~= " #expected, detail); \
        }                                                                        \
    } while (0)

#define EXPECT_CONTAINS(haystack, needle)                                        \
    do {                                                                         \
        ++g_checks;                                                              \
        const std::string& haystack_value = (haystack);                          \
        const std::string needle_value = (needle);                               \
        if (haystack_value.find(needle_value) == std::string::npos) {            \
            RecordFailure(__FILE__, __LINE__, "expected to contain",             \
                          " <" + needle_value + "> in: " + haystack_value);      \
        }                                                                        \
    } while (0)

#define EXPECT_NOT_CONTAINS(haystack, needle)                                    \
    do {                                                                         \
        ++g_checks;                                                              \
        const std::string& haystack_value = (haystack);                          \
        const std::string needle_value = (needle);                               \
        if (haystack_value.find(needle_value) != std::string::npos) {            \
            RecordFailure(__FILE__, __LINE__, "expected NOT to contain",         \
                          " <" + needle_value + "> in: " + haystack_value);      \
        }                                                                        \
    } while (0)

void TestPaperConstants() {
    EXPECT_NEAR(cefpdf::kMmPerInch, 25.4, 1e-9);
    EXPECT_NEAR(cefpdf::kPaperA4WidthMm, 210.0, 1e-9);
    EXPECT_NEAR(cefpdf::kPaperA4HeightMm, 297.0, 1e-9);
    EXPECT_NEAR(cefpdf::kPaperA4WidthIn, 8.2677165354, 1e-6);
    EXPECT_NEAR(cefpdf::kPaperA4HeightIn, 11.6929133858, 1e-6);
    EXPECT_NEAR(cefpdf::kDefaultMarginMm, 25.4, 1e-9);
}

void TestDeriveOutputPdfPath() {
    EXPECT_EQ(cefpdf::DeriveOutputPdfPath("article.html"), std::string("article.pdf"));
    EXPECT_EQ(cefpdf::DeriveOutputPdfPath("./local.html"), std::string("./local.pdf"));
    EXPECT_EQ(cefpdf::DeriveOutputPdfPath("/tmp/dir.d/report.html"),
              std::string("/tmp/dir.d/report.pdf"));
    EXPECT_EQ(cefpdf::DeriveOutputPdfPath("/tmp/dir.d/report"),
              std::string("/tmp/dir.d/report.pdf"));
    EXPECT_EQ(cefpdf::DeriveOutputPdfPath("file:///tmp/doc.html"),
              std::string("/tmp/doc.pdf"));
    EXPECT_EQ(cefpdf::DeriveOutputPdfPath("https://example.com/page.html"),
              std::string("output.pdf"));
    EXPECT_EQ(cefpdf::DeriveOutputPdfPath("http://example.com"), std::string("output.pdf"));
    EXPECT_EQ(cefpdf::DeriveOutputPdfPath("no_ext"), std::string("no_ext.pdf"));
    EXPECT_EQ(cefpdf::DeriveOutputPdfPath("archive.tar.gz"), std::string("archive.tar.pdf"));
    EXPECT_EQ(cefpdf::DeriveOutputPdfPath(""), std::string(".pdf"));
}

void TestParseMillimeters() {
    double value = -1.0;
    EXPECT_TRUE(cefpdf::ParseMillimeters("0", value));
    EXPECT_NEAR(value, 0.0, 1e-9);
    EXPECT_TRUE(cefpdf::ParseMillimeters("25.4", value));
    EXPECT_NEAR(value, 25.4, 1e-9);
    EXPECT_TRUE(cefpdf::ParseMillimeters("12", value));
    EXPECT_NEAR(value, 12.0, 1e-9);
    EXPECT_TRUE(cefpdf::ParseMillimeters(".5", value));
    EXPECT_NEAR(value, 0.5, 1e-9);
    EXPECT_TRUE(cefpdf::ParseMillimeters("1e2", value));
    EXPECT_NEAR(value, 100.0, 1e-9);

    EXPECT_FALSE(cefpdf::ParseMillimeters("", value));
    EXPECT_FALSE(cefpdf::ParseMillimeters("-1", value));
    EXPECT_FALSE(cefpdf::ParseMillimeters("abc", value));
    EXPECT_FALSE(cefpdf::ParseMillimeters("20mm", value));
    EXPECT_FALSE(cefpdf::ParseMillimeters("20 ", value));
    EXPECT_FALSE(cefpdf::ParseMillimeters(" 20", value));
    EXPECT_FALSE(cefpdf::ParseMillimeters("nan", value));
    EXPECT_FALSE(cefpdf::ParseMillimeters("inf", value));
    EXPECT_FALSE(cefpdf::ParseMillimeters("--5", value));
    EXPECT_FALSE(cefpdf::ParseMillimeters(".", value));
}

void TestEscapeHtml() {
    EXPECT_EQ(cefpdf::EscapeHtml(""), std::string(""));
    EXPECT_EQ(cefpdf::EscapeHtml("plain text"), std::string("plain text"));
    EXPECT_EQ(cefpdf::EscapeHtml("&<>\"'"),
              std::string("&amp;&lt;&gt;&quot;&#39;"));
    EXPECT_EQ(cefpdf::EscapeHtml("Tom & Jerry's <b>bold</b>"),
              std::string("Tom &amp; Jerry&#39;s &lt;b&gt;bold&lt;/b&gt;"));
    EXPECT_EQ(cefpdf::EscapeHtml("ёлка"), std::string("ёлка"));
}

void TestDecodeURIComponent() {
    EXPECT_EQ(cefpdf::DecodeURIComponent(""), std::string(""));
    EXPECT_EQ(cefpdf::DecodeURIComponent("abc"), std::string("abc"));
    EXPECT_EQ(cefpdf::DecodeURIComponent("a%20b"), std::string("a b"));
    EXPECT_EQ(cefpdf::DecodeURIComponent("a+b"), std::string("a b"));
    EXPECT_EQ(cefpdf::DecodeURIComponent("%2B"), std::string("+"));
    EXPECT_EQ(cefpdf::DecodeURIComponent("%C3%A9"), std::string("é"));
    EXPECT_EQ(cefpdf::DecodeURIComponent("%D0%B5%D0%BB"), std::string("ел"));
    EXPECT_EQ(cefpdf::DecodeURIComponent("%zz"), std::string("%zz"));
    EXPECT_EQ(cefpdf::DecodeURIComponent("%2"), std::string("%2"));
    EXPECT_EQ(cefpdf::DecodeURIComponent("%"), std::string("%"));
    EXPECT_EQ(cefpdf::DecodeURIComponent("100%"), std::string("100%"));
}

void TestReplaceAll() {
    std::string text = "aXbXc";
    cefpdf::ReplaceAll(text, "X", "-");
    EXPECT_EQ(text, std::string("a-b-c"));

    text = "nothing here";
    cefpdf::ReplaceAll(text, "Z", "-");
    EXPECT_EQ(text, std::string("nothing here"));

    text = "XXX";
    cefpdf::ReplaceAll(text, "X", "Y");
    EXPECT_EQ(text, std::string("YYY"));

    text = "abc";
    cefpdf::ReplaceAll(text, "", "-");
    EXPECT_EQ(text, std::string("abc"));

    text = "aXb";
    cefpdf::ReplaceAll(text, "X", "XY");
    EXPECT_EQ(text, std::string("aXYb"));
}

void TestBuildDefaultPageStyle() {
    cefpdf::PrintOptions opts;

    // Default options: portrait A4, 25.4 mm margins, CSS header
    // placeholder, page counters and first-page header suppression.
    std::string css = cefpdf::BuildDefaultPageStyle(opts);
    EXPECT_CONTAINS(css, "@page { size: A4;");
    EXPECT_CONTAINS(css, "margin: 25.4mm 25.4mm 25.4mm 25.4mm;");
    EXPECT_CONTAINS(css, "content: \"__CEF_HEADER_TEXT__\"");
    EXPECT_CONTAINS(css, "counter(page)");
    EXPECT_CONTAINS(css, "counter(pages)");
    EXPECT_CONTAINS(css, "@page :first { @top-center { content: none; } }");
    EXPECT_CONTAINS(css, "font: 8.5pt sans-serif;");

    // Distinct margins are emitted in top right bottom left order.
    opts.margin_top = 40.0;
    opts.margin_right = 15.0;
    opts.margin_bottom = 20.0;
    opts.margin_left = 10.0;
    css = cefpdf::BuildDefaultPageStyle(opts);
    EXPECT_CONTAINS(css, "margin: 40mm 15mm 20mm 10mm;");

    // Landscape switches the sheet orientation keyword.
    opts = cefpdf::PrintOptions{};
    opts.landscape = true;
    css = cefpdf::BuildDefaultPageStyle(opts);
    EXPECT_CONTAINS(css, "size: A4 landscape;");

    // Showing the header on the first page drops the :first override.
    opts = cefpdf::PrintOptions{};
    opts.hide_first_page_header = false;
    css = cefpdf::BuildDefaultPageStyle(opts);
    EXPECT_NOT_CONTAINS(css, "@page :first");
    EXPECT_CONTAINS(css, "content: \"__CEF_HEADER_TEXT__\"");

    // A custom header moves the top box to CEF and removes the :first rule.
    opts = cefpdf::PrintOptions{};
    opts.custom_header_template = "<b>{{title}}</b>";
    css = cefpdf::BuildDefaultPageStyle(opts);
    EXPECT_CONTAINS(css, "@top-center { content: none; }");
    EXPECT_NOT_CONTAINS(css, "__CEF_HEADER_TEXT__");
    EXPECT_NOT_CONTAINS(css, "@page :first");
    EXPECT_CONTAINS(css, "counter(page)");

    // A custom footer replaces the CSS page counters.
    opts = cefpdf::PrintOptions{};
    opts.custom_footer_template = "<div>F</div>";
    css = cefpdf::BuildDefaultPageStyle(opts);
    EXPECT_CONTAINS(css, "@bottom-center { content: none; }");
    EXPECT_NOT_CONTAINS(css, "counter(page)");
    EXPECT_CONTAINS(css, "content: \"__CEF_HEADER_TEXT__\"");

    // Disabled headers and footers clear both margin boxes.
    opts = cefpdf::PrintOptions{};
    opts.enable_header_footer = false;
    css = cefpdf::BuildDefaultPageStyle(opts);
    EXPECT_CONTAINS(css, "@top-center { content: none; }");
    EXPECT_CONTAINS(css, "@bottom-center { content: none; }");
    EXPECT_NOT_CONTAINS(css, "__CEF_HEADER_TEXT__");
    EXPECT_NOT_CONTAINS(css, "counter(page)");
    EXPECT_NOT_CONTAINS(css, "@page :first");
}

void TestBuildHeaderTemplate() {
    cefpdf::PrintOptions opts;
    cefpdf::MetaFields meta;
    meta.title = "Report";
    meta.author = "John Doe";
    meta.published = "2026-12-22";

    // Without a custom template the default header comes from CSS, so
    // the CEF template is an empty suppression block.
    EXPECT_EQ(cefpdf::BuildHeaderTemplate(opts, meta), std::string("<div></div>"));

    opts.custom_header_template = "<b>{{title}}</b> by {{author}} ({{published}})";
    opts.margin_left = 10.0;
    opts.margin_right = 20.0;
    meta.title = "T&1";
    meta.author = "A<B";
    meta.published = "2026";

    std::string header = cefpdf::BuildHeaderTemplate(opts, meta);
    EXPECT_NOT_CONTAINS(header, "{{title}}");
    EXPECT_NOT_CONTAINS(header, "{{author}}");
    EXPECT_NOT_CONTAINS(header, "{{published}}");
    EXPECT_CONTAINS(header, "<b>T&amp;1</b> by A&lt;B (2026)");
    EXPECT_CONTAINS(header, "padding-left: 10mm;");
    EXPECT_CONTAINS(header, "padding-right: 20mm;");
    EXPECT_CONTAINS(header, "text-align: center;");
}

void TestBuildFooterTemplate() {
    cefpdf::PrintOptions opts;

    // Without a custom template the page number comes from CSS, so the
    // CEF template is an empty suppression block.
    EXPECT_EQ(cefpdf::BuildFooterTemplate(opts), std::string("<div></div>"));

    opts.custom_footer_template = "<div>custom footer</div>";
    EXPECT_EQ(cefpdf::BuildFooterTemplate(opts), std::string("<div>custom footer</div>"));
}

void TestBuildMetaProbeScript() {
    cefpdf::PrintOptions opts;
    std::string script = cefpdf::BuildMetaProbeScript(opts);

    // Metadata collection and reporting.
    EXPECT_CONTAINS(script, "document.title");
    EXPECT_CONTAINS(script, "meta[name=\"author\"");
    EXPECT_CONTAINS(script, "time[datetime]");
    EXPECT_CONTAINS(script, "console.log('__CEF_META__:'");
    EXPECT_CONTAINS(script, "encodeURIComponent(title)");

    // Style injection with the generated @page rule and the header
    // placeholder filled by the script at runtime.
    EXPECT_CONTAINS(script, "createElement('style')");
    EXPECT_CONTAINS(script, "@page { size: A4;");
    EXPECT_CONTAINS(script, "content: \\\"__CEF_HEADER_TEXT__\\\"");
    EXPECT_CONTAINS(script, "toUpperCase()");
    EXPECT_CONTAINS(script, "@page :first");
    EXPECT_CONTAINS(script, "split('__CEF_HEADER_TEXT__').join(");

    // A custom header suppresses the CSS top box in the injected rule.
    opts.custom_header_template = "<b>H</b>";
    script = cefpdf::BuildMetaProbeScript(opts);
    EXPECT_CONTAINS(script, "@top-center { content: none; }");
    EXPECT_NOT_CONTAINS(script, "__CEF_HEADER_TEXT__");
}

void TestParseMetaMessage() {
    cefpdf::MetaFields meta;

    EXPECT_TRUE(cefpdf::ParseMetaMessage(
        "__CEF_META__:My%20Title|John%20Doe|2026-12-22", meta));
    EXPECT_EQ(meta.title, std::string("My Title"));
    EXPECT_EQ(meta.author, std::string("John Doe"));
    EXPECT_EQ(meta.published, std::string("2026-12-22"));

    EXPECT_TRUE(cefpdf::ParseMetaMessage("__CEF_META__:||", meta));
    EXPECT_EQ(meta.title, std::string(""));
    EXPECT_EQ(meta.author, std::string(""));
    EXPECT_EQ(meta.published, std::string(""));

    EXPECT_TRUE(cefpdf::ParseMetaMessage("__CEF_META__:only", meta));
    EXPECT_EQ(meta.title, std::string("only"));
    EXPECT_EQ(meta.author, std::string(""));
    EXPECT_EQ(meta.published, std::string(""));

    EXPECT_TRUE(cefpdf::ParseMetaMessage("__CEF_META__:t|a", meta));
    EXPECT_EQ(meta.title, std::string("t"));
    EXPECT_EQ(meta.author, std::string("a"));
    EXPECT_EQ(meta.published, std::string(""));

    EXPECT_TRUE(cefpdf::ParseMetaMessage("__CEF_META__:", meta));
    EXPECT_EQ(meta.title, std::string(""));

    EXPECT_TRUE(cefpdf::ParseMetaMessage("__CEF_META__:a%7Cb|c|d", meta));
    EXPECT_EQ(meta.title, std::string("a|b"));

    EXPECT_FALSE(cefpdf::ParseMetaMessage("plain console message", meta));
    EXPECT_FALSE(cefpdf::ParseMetaMessage("", meta));
}

void TestParseArgumentsRequiresInput() {
    Argv args({"cef-pdf-printer"});
    cefpdf::PrintOptions opts;
    std::string error;
    EXPECT_FALSE(cefpdf::ParseArguments(args.argc(), args.argv(), opts, error));
    EXPECT_CONTAINS(error, "input document");

    Argv empty({"cef-pdf-printer", "--landscape"});
    error.clear();
    EXPECT_FALSE(cefpdf::ParseArguments(empty.argc(), empty.argv(), opts, error));
    EXPECT_CONTAINS(error, "input document");
}

void TestParseArgumentsDefaults() {
    Argv args({"cef-pdf-printer", "in.html"});
    cefpdf::PrintOptions opts;
    std::string error;
    EXPECT_TRUE(cefpdf::ParseArguments(args.argc(), args.argv(), opts, error));
    EXPECT_EQ(opts.target_url, std::string("in.html"));
    EXPECT_EQ(opts.output_pdf, std::string("in.pdf"));
    EXPECT_FALSE(opts.landscape);
    EXPECT_NEAR(opts.margin_top, 25.4, 1e-9);
    EXPECT_NEAR(opts.margin_bottom, 25.4, 1e-9);
    EXPECT_NEAR(opts.margin_left, 25.4, 1e-9);
    EXPECT_NEAR(opts.margin_right, 25.4, 1e-9);
    EXPECT_TRUE(opts.enable_header_footer);
    EXPECT_TRUE(opts.hide_first_page_header);
    EXPECT_TRUE(opts.custom_header_template.empty());
    EXPECT_TRUE(opts.custom_footer_template.empty());
}

void TestParseArgumentsExplicitOutput() {
    Argv args({"cef-pdf-printer", "in.html", "out.pdf"});
    cefpdf::PrintOptions opts;
    std::string error;
    EXPECT_TRUE(cefpdf::ParseArguments(args.argc(), args.argv(), opts, error));
    EXPECT_EQ(opts.output_pdf, std::string("out.pdf"));

    Argv remote({"cef-pdf-printer", "https://example.com/page.html"});
    EXPECT_TRUE(cefpdf::ParseArguments(remote.argc(), remote.argv(), opts, error));
    EXPECT_EQ(opts.output_pdf, std::string("output.pdf"));
}

void TestParseArgumentsOrientation() {
    cefpdf::PrintOptions opts;
    std::string error;

    Argv landscape({"cef-pdf-printer", "in.html", "--landscape"});
    opts = cefpdf::PrintOptions{};
    EXPECT_TRUE(cefpdf::ParseArguments(landscape.argc(), landscape.argv(), opts, error));
    EXPECT_TRUE(opts.landscape);

    Argv portrait({"cef-pdf-printer", "in.html", "--portrait"});
    opts = cefpdf::PrintOptions{};
    EXPECT_TRUE(cefpdf::ParseArguments(portrait.argc(), portrait.argv(), opts, error));
    EXPECT_FALSE(opts.landscape);
}

void TestParseArgumentsMargins() {
    cefpdf::PrintOptions opts;
    std::string error;

    Argv uniform({"cef-pdf-printer", "in.html", "--margin", "15"});
    opts = cefpdf::PrintOptions{};
    EXPECT_TRUE(cefpdf::ParseArguments(uniform.argc(), uniform.argv(), opts, error));
    EXPECT_NEAR(opts.margin_top, 15.0, 1e-9);
    EXPECT_NEAR(opts.margin_bottom, 15.0, 1e-9);
    EXPECT_NEAR(opts.margin_left, 15.0, 1e-9);
    EXPECT_NEAR(opts.margin_right, 15.0, 1e-9);

    Argv override_top({"cef-pdf-printer", "in.html", "--margin", "15", "--margin-top", "40"});
    opts = cefpdf::PrintOptions{};
    EXPECT_TRUE(cefpdf::ParseArguments(override_top.argc(), override_top.argv(), opts, error));
    EXPECT_NEAR(opts.margin_top, 40.0, 1e-9);
    EXPECT_NEAR(opts.margin_bottom, 15.0, 1e-9);

    Argv sides({"cef-pdf-printer", "in.html", "--margin-left", "12",
                "--margin-right", "13", "--margin-bottom", "14"});
    opts = cefpdf::PrintOptions{};
    EXPECT_TRUE(cefpdf::ParseArguments(sides.argc(), sides.argv(), opts, error));
    EXPECT_NEAR(opts.margin_left, 12.0, 1e-9);
    EXPECT_NEAR(opts.margin_right, 13.0, 1e-9);
    EXPECT_NEAR(opts.margin_bottom, 14.0, 1e-9);
    EXPECT_NEAR(opts.margin_top, 25.4, 1e-9);

    Argv none({"cef-pdf-printer", "in.html", "--no-margins"});
    opts = cefpdf::PrintOptions{};
    EXPECT_TRUE(cefpdf::ParseArguments(none.argc(), none.argv(), opts, error));
    EXPECT_NEAR(opts.margin_top, 0.0, 1e-9);
    EXPECT_NEAR(opts.margin_bottom, 0.0, 1e-9);
    EXPECT_NEAR(opts.margin_left, 0.0, 1e-9);
    EXPECT_NEAR(opts.margin_right, 0.0, 1e-9);
}

void TestParseArgumentsHeaderFooter() {
    cefpdf::PrintOptions opts;
    std::string error;

    Argv disabled({"cef-pdf-printer", "in.html", "--no-header-footer"});
    opts = cefpdf::PrintOptions{};
    EXPECT_TRUE(cefpdf::ParseArguments(disabled.argc(), disabled.argv(), opts, error));
    EXPECT_FALSE(opts.enable_header_footer);

    Argv shown({"cef-pdf-printer", "in.html", "--show-first-header"});
    opts = cefpdf::PrintOptions{};
    EXPECT_TRUE(cefpdf::ParseArguments(shown.argc(), shown.argv(), opts, error));
    EXPECT_FALSE(opts.hide_first_page_header);
    EXPECT_TRUE(opts.enable_header_footer);

    Argv header({"cef-pdf-printer", "in.html", "--header", "<div>H {{title}}</div>"});
    opts = cefpdf::PrintOptions{};
    EXPECT_TRUE(cefpdf::ParseArguments(header.argc(), header.argv(), opts, error));
    EXPECT_TRUE(opts.enable_header_footer);
    EXPECT_EQ(opts.custom_header_template, std::string("<div>H {{title}}</div>"));

    Argv footer({"cef-pdf-printer", "in.html", "--footer", "<div>F</div>"});
    opts = cefpdf::PrintOptions{};
    EXPECT_TRUE(cefpdf::ParseArguments(footer.argc(), footer.argv(), opts, error));
    EXPECT_TRUE(opts.enable_header_footer);
    EXPECT_EQ(opts.custom_footer_template, std::string("<div>F</div>"));
}

void TestParseArgumentsErrors() {
    cefpdf::PrintOptions opts;
    std::string error;

    Argv bad_value({"cef-pdf-printer", "in.html", "--margin", "abc"});
    EXPECT_FALSE(cefpdf::ParseArguments(bad_value.argc(), bad_value.argv(), opts, error));
    EXPECT_CONTAINS(error, "--margin");

    Argv missing_value({"cef-pdf-printer", "in.html", "--margin"});
    error.clear();
    EXPECT_FALSE(cefpdf::ParseArguments(missing_value.argc(), missing_value.argv(), opts, error));
    EXPECT_CONTAINS(error, "incomplete");

    Argv unknown({"cef-pdf-printer", "in.html", "--bogus"});
    error.clear();
    EXPECT_FALSE(cefpdf::ParseArguments(unknown.argc(), unknown.argv(), opts, error));
    EXPECT_CONTAINS(error, "--bogus");

    Argv trailing_output({"cef-pdf-printer", "in.html", "--landscape", "out.pdf"});
    error.clear();
    EXPECT_FALSE(cefpdf::ParseArguments(trailing_output.argc(), trailing_output.argv(), opts, error));
    EXPECT_CONTAINS(error, "out.pdf");

    Argv missing_header({"cef-pdf-printer", "in.html", "--header"});
    error.clear();
    EXPECT_FALSE(cefpdf::ParseArguments(missing_header.argc(), missing_header.argv(), opts, error));
    EXPECT_CONTAINS(error, "incomplete");

    Argv negative({"cef-pdf-printer", "in.html", "--margin", "-5"});
    error.clear();
    EXPECT_FALSE(cefpdf::ParseArguments(negative.argc(), negative.argv(), opts, error));
    EXPECT_CONTAINS(error, "--margin");
}

void TestParseArgumentsMarginBounds() {
    cefpdf::PrintOptions opts;
    std::string error;

    Argv too_tall({"cef-pdf-printer", "in.html", "--margin", "200"});
    EXPECT_FALSE(cefpdf::ParseArguments(too_tall.argc(), too_tall.argv(), opts, error));
    EXPECT_CONTAINS(error, "297");

    Argv too_wide({"cef-pdf-printer", "in.html", "--margin", "120"});
    error.clear();
    EXPECT_FALSE(cefpdf::ParseArguments(too_wide.argc(), too_wide.argv(), opts, error));
    EXPECT_CONTAINS(error, "210");

    Argv wide({"cef-pdf-printer", "in.html", "--margin", "100"});
    error.clear();
    EXPECT_TRUE(cefpdf::ParseArguments(wide.argc(), wide.argv(), opts, error));
}

void TestBuildUsage() {
    std::string usage = cefpdf::BuildUsage("cef-pdf-printer");
    EXPECT_CONTAINS(usage, "Usage: cef-pdf-printer");
    EXPECT_CONTAINS(usage, "A4 (210 x 297 mm)");
    EXPECT_CONTAINS(usage, "25.4 mm (1 inch)");
    EXPECT_CONTAINS(usage, "--portrait");
    EXPECT_CONTAINS(usage, "--landscape");
    EXPECT_CONTAINS(usage, "--margin <mm>");
    EXPECT_CONTAINS(usage, "--margin-top <mm>");
    EXPECT_CONTAINS(usage, "--margin-bottom <mm>");
    EXPECT_CONTAINS(usage, "--margin-left <mm>");
    EXPECT_CONTAINS(usage, "--margin-right <mm>");
    EXPECT_CONTAINS(usage, "--no-margins");
    EXPECT_CONTAINS(usage, "--show-first-header");
    EXPECT_CONTAINS(usage, "--no-header-footer");
    EXPECT_CONTAINS(usage, "--header");
    EXPECT_CONTAINS(usage, "--footer");
    EXPECT_CONTAINS(usage, "--help");
}

}  // namespace

/**
 * @brief Runs the whole unit test suite.
 *
 * @return 0 when every expectation passed, 1 otherwise.
 */
int main() {
    RunTest("paper constants", TestPaperConstants);
    RunTest("derive output pdf path", TestDeriveOutputPdfPath);
    RunTest("parse millimeters", TestParseMillimeters);
    RunTest("escape html", TestEscapeHtml);
    RunTest("decode uri component", TestDecodeURIComponent);
    RunTest("replace all", TestReplaceAll);
    RunTest("build default page style", TestBuildDefaultPageStyle);
    RunTest("build header template", TestBuildHeaderTemplate);
    RunTest("build footer template", TestBuildFooterTemplate);
    RunTest("build meta probe script", TestBuildMetaProbeScript);
    RunTest("parse meta message", TestParseMetaMessage);
    RunTest("parse arguments requires input", TestParseArgumentsRequiresInput);
    RunTest("parse arguments defaults", TestParseArgumentsDefaults);
    RunTest("parse arguments explicit output", TestParseArgumentsExplicitOutput);
    RunTest("parse arguments orientation", TestParseArgumentsOrientation);
    RunTest("parse arguments margins", TestParseArgumentsMargins);
    RunTest("parse arguments header footer", TestParseArgumentsHeaderFooter);
    RunTest("parse arguments errors", TestParseArgumentsErrors);
    RunTest("parse arguments margin bounds", TestParseArgumentsMarginBounds);
    RunTest("build usage", TestBuildUsage);

    if (g_failures == 0) {
        std::printf("OK: %d checks passed\n", g_checks);
        return 0;
    }
    std::printf("FAILED: %d of %d checks failed\n", g_failures, g_checks);
    return 1;
}
