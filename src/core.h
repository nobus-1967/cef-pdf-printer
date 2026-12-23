/**
 * @file core.h
 * @brief CEF-independent core of the cef-pdf-printer CLI: option parsing,
 *        output path derivation, HTML escaping, URI decoding and the
 *        header/footer template builders.
 */

#ifndef CEF_PDF_PRINTER_CORE_H_
#define CEF_PDF_PRINTER_CORE_H_

#include <string>

namespace cefpdf {

/** Millimeters per inch used for the millimeter-to-inch conversion. */
inline constexpr double kMmPerInch = 25.4;

/** Short side of the A4 sheet in millimeters. */
inline constexpr double kPaperA4WidthMm = 210.0;

/** Long side of the A4 sheet in millimeters. */
inline constexpr double kPaperA4HeightMm = 297.0;

/** Short side of the A4 sheet in inches, the unit expected by CEF. */
inline constexpr double kPaperA4WidthIn = kPaperA4WidthMm / kMmPerInch;

/** Long side of the A4 sheet in inches, the unit expected by CEF. */
inline constexpr double kPaperA4HeightIn = kPaperA4HeightMm / kMmPerInch;

/** Default margin applied to every side in millimeters (1 inch). */
inline constexpr double kDefaultMarginMm = kMmPerInch;

/** Marker prefix used by the in-page probe script to report document metadata. */
inline constexpr const char* kMetaMessagePrefix = "__CEF_META__:";

/**
 * @brief User-configurable printing options.
 *
 * The defaults follow the documented behavior: A4 portrait sheet with a
 * 1 inch (25.4 mm) margin on every side, headers and footers enabled with
 * the header hidden on the first page. Margin values are stored in
 * millimeters and converted to inches when the CEF print settings are
 * filled in.
 */
struct PrintOptions {
    /** Input document given on the command line: a local path or a URL. */
    std::string target_url;

    /** Path of the PDF file that receives the rendered document. */
    std::string output_pdf;

    /** When true the sheet is printed in landscape A4 orientation. */
    bool landscape = false;

    /** Top margin in millimeters. */
    double margin_top = kDefaultMarginMm;

    /** Bottom margin in millimeters. */
    double margin_bottom = kDefaultMarginMm;

    /** Left margin in millimeters. */
    double margin_left = kDefaultMarginMm;

    /** Right margin in millimeters. */
    double margin_right = kDefaultMarginMm;

    /** When false the header and the footer are not printed at all. */
    bool enable_header_footer = true;

    /**
     * When true the default header is suppressed on the first printed
     * page. Applies to the CSS-based default header only; custom HTML
     * templates are rendered on every page.
     */
    bool hide_first_page_header = true;

    /** Custom header template; empty selects the default CSS header. */
    std::string custom_header_template;

    /** Custom footer template; empty selects the default CSS footer. */
    std::string custom_footer_template;
};

/**
 * @brief Document metadata extracted from the page before printing.
 *
 * All fields are expected to be HTML-escaped when they are substituted
 * into a header template.
 */
struct MetaFields {
    /** Document title taken from `<title>` or a fallback meta element. */
    std::string title;

    /** Document author taken from an author meta element. */
    std::string author;

    /** Publication date taken from a date meta or `<time>` element. */
    std::string published;
};

/**
 * @brief Derives the output PDF path from the input document argument.
 *
 * A `file://` prefix is stripped first. Remote inputs (anything with a
 * scheme separator) map to `output.pdf` in the current directory, local
 * inputs replace the last extension with `.pdf` or append `.pdf` when the
 * file name has no extension.
 *
 * @param input raw input argument as given on the command line.
 * @return the derived output path.
 */
std::string DeriveOutputPdfPath(const std::string& input);

/**
 * @brief Parses a non-negative millimeter value.
 *
 * The whole string must be consumed by the numeric parser, so trailing
 * units or whitespace are rejected. Non-finite values such as `nan` and
 * `inf` are rejected as well.
 *
 * @param str candidate numeric string.
 * @param out_value receives the parsed value on success.
 * @return true when the string is a valid non-negative millimeter value.
 */
bool ParseMillimeters(const std::string& str, double& out_value);

/**
 * @brief Escapes the five HTML special characters in a plain text fragment.
 *
 * @param raw untrusted text, typically page metadata.
 * @return the fragment safe for interpolation into HTML markup.
 */
std::string EscapeHtml(const std::string& raw);

/**
 * @brief Decodes an `encodeURIComponent` payload back to plain text.
 *
 * `%XX` sequences become raw bytes, `+` becomes a space and malformed
 * escapes are kept verbatim. Decoded bytes pass through unchanged, so
 * UTF-8 sequences survive the round trip.
 *
 * @param encoded percent-encoded payload.
 * @return the decoded text.
 */
std::string DecodeURIComponent(const std::string& encoded);

/**
 * @brief Replaces every occurrence of a substring in place.
 *
 * @param text string to modify.
 * @param from needle to search for; an empty needle makes this a no-op.
 * @param to replacement text inserted for each match.
 */
void ReplaceAll(std::string& text, const std::string& from, const std::string& to);

/**
 * @brief Builds the complete CEF header template for a custom header.
 *
 * The `{{author}}`, `{{title}}` and `{{published}}` placeholders of the
 * user-supplied template are substituted with the HTML-escaped metadata
 * and the result is wrapped into a centered block padded with the
 * configured page margins. Custom templates are rendered by CEF on every
 * printed page; the first-page hiding only applies to the default header.
 *
 * @param opts printing options providing margins and the custom template.
 * @param meta document metadata substituted into the template.
 * @return the header template HTML expected by `CefPdfPrintSettings`.
 */
std::string BuildHeaderTemplate(const PrintOptions& opts, const MetaFields& meta);

/**
 * @brief Builds the complete CEF footer template.
 *
 * A custom template is taken verbatim with its placeholders substituted,
 * otherwise an empty content block is produced to suppress the default
 * page number rendered by CEF (the default footer comes from CSS).
 *
 * @param opts printing options providing the custom template.
 * @return the footer template HTML expected by `CefPdfPrintSettings`.
 */
std::string BuildFooterTemplate(const PrintOptions& opts);

/**
 * @brief Builds the `@page` CSS rule injected into the loaded document.
 *
 * The rule fixes the A4 sheet size (portrait or landscape), applies the
 * configured margins in millimeters and defines the margin boxes:
 *
 * - the bottom box shows `PAGE n OF m` counters unless a custom CEF
 *   footer template replaces it,
 * - the top box carries the `__CEF_HEADER_TEXT__` placeholder that the
 *   probe script fills with the default header line, or `none` when a
 *   custom CEF header is used or headers are disabled,
 * - when the first-page header is hidden an additional `@page :first`
 *   rule clears the top box on the first printed page.
 *
 * The rule is appended after author styles, so it overrides any `@page`
 * rules shipped with the document.
 *
 * @param opts printing options providing margins, orientation and
 *             template selection.
 * @return the CSS text to inject into the page.
 */
std::string BuildDefaultPageStyle(const PrintOptions& opts);

/**
 * @brief Builds the in-page probe script for the loaded document.
 *
 * The returned script collects the document metadata, formats the default
 * header line (`author, TITLE (published)`, title uppercased), injects a
 * `<style>` element with the `@page` margin boxes that implement the
 * default header and footer (including the `:first` page suppression)
 * and finally reports the metadata through `console.log` using the
 * `__CEF_META__:<title>|<author>|<published>` envelope with every field
 * percent-encoded. The CSS injection happens before the report, so a
 * print started on the report message always sees the final styles.
 *
 * @param opts printing options providing margins and template selection.
 * @return the JavaScript source to execute in the page.
 */
std::string BuildMetaProbeScript(const PrintOptions& opts);

/**
 * @brief Parses the metadata probe message emitted by the page script.
 *
 * Recognizes messages shaped as `__CEF_META__:<title>|<author>|<published>`
 * where each field is an `encodeURIComponent` payload. Fields missing from
 * the payload are reported as empty strings.
 *
 * @param message raw console message forwarded by CEF.
 * @param meta receives the decoded metadata on success.
 * @return true when the message carries the metadata prefix.
 */
bool ParseMetaMessage(const std::string& message, MetaFields& meta);

/**
 * @brief Parses the command line into printing options.
 *
 * The first argument is the input document and an optional second argument
 * that does not start with `--` is taken as the output PDF path; otherwise
 * the output path is derived from the input. All remaining arguments are
 * matched against the supported flags in any order. The margins must leave
 * a printable area inside the A4 sheet.
 *
 * @param argc argument count as received by `main`.
 * @param argv argument vector as received by `main`.
 * @param opts receives the parsed options on success.
 * @param error receives a human-readable message on failure.
 * @return true when the command line is valid.
 */
bool ParseArguments(int argc, char* argv[], PrintOptions& opts, std::string& error);

/**
 * @brief Builds the usage text shown for invalid command lines.
 *
 * @param prog_name program name as invoked by the user.
 * @return multi-line usage description.
 */
std::string BuildUsage(const std::string& prog_name);

}  // namespace cefpdf

#endif  // CEF_PDF_PRINTER_CORE_H_
