/**
 * @file core.cpp
 * @brief Implementation of the CEF-independent core helpers declared in
 *        core.h.
 */

#include "core.h"

#include <cmath>
#include <cctype>
#include <sstream>

namespace cefpdf {

namespace {

/**
 * @brief Checks whether a string starts with the given prefix.
 *
 * @param text string to inspect.
 * @param prefix prefix to look for.
 * @return true when `text` begins with `prefix`.
 */
bool StartsWith(const std::string& text, const std::string& prefix) {
    return text.rfind(prefix, 0) == 0;
}

/**
 * @brief Converts a character pair of two hexadecimal digits to a byte.
 *
 * @param hi high-order digit.
 * @param lo low-order digit.
 * @return the decoded byte value, or -1 when a digit is not hexadecimal.
 */
int HexPairToByte(char hi, char lo) {
    auto decode = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    int high = decode(hi);
    int low = decode(lo);
    if (high < 0 || low < 0) return -1;
    return (high << 4) | low;
}

/**
 * @brief Formats a millimeter value as fixed-point CSS text.
 *
 * @param mm value in millimeters.
 * @return textual representation without a trailing zero fraction.
 */
std::string MillimetersToCss(double mm) {
    std::ostringstream out;
    out << mm;
    return out.str();
}

/**
 * @brief Escapes a fragment for embedding into a single-quoted JavaScript
 *        string literal.
 *
 * Backslashes, quotes and line terminators are escaped so that arbitrary
 * CSS text survives the round trip through the generated probe script.
 *
 * @param raw raw text, typically the generated `@page` CSS rule.
 * @return the text safe for a single-quoted JavaScript string.
 */
std::string EscapeJsString(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (char c : raw) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '\'': out += "\\'"; break;
            case '"':  out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

}  // namespace

std::string DeriveOutputPdfPath(const std::string& input) {
    std::string clean = input;
    const std::string file_prefix = "file://";
    if (StartsWith(clean, file_prefix)) {
        clean = clean.substr(file_prefix.size());
    }
    if (clean.find("://") != std::string::npos) {
        return "output.pdf";
    }
    size_t dot_pos = clean.find_last_of('.');
    size_t slash_pos = clean.find_last_of('/');
    if (dot_pos != std::string::npos && (slash_pos == std::string::npos || dot_pos > slash_pos)) {
        return clean.substr(0, dot_pos) + ".pdf";
    }
    return clean + ".pdf";
}

bool ParseMillimeters(const std::string& str, double& out_value) {
    if (str.empty() || std::isspace(static_cast<unsigned char>(str[0]))) {
        return false;
    }
    try {
        size_t pos = 0;
        double val = std::stod(str, &pos);
        if (pos != str.length() || val < 0.0 || !std::isfinite(val)) {
            return false;
        }
        out_value = val;
        return true;
    } catch (...) {
        return false;
    }
}

std::string EscapeHtml(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (char c : raw) {
        switch (c) {
            case '&':  out.append("&amp;"); break;
            case '<':  out.append("&lt;"); break;
            case '>':  out.append("&gt;"); break;
            case '"':  out.append("&quot;"); break;
            case '\'': out.append("&#39;"); break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

std::string DecodeURIComponent(const std::string& encoded) {
    std::string out;
    out.reserve(encoded.size());
    for (size_t i = 0; i < encoded.size(); ++i) {
        char c = encoded[i];
        if (c == '+') {
            out.push_back(' ');
        } else if (c == '%' && i + 2 < encoded.size()) {
            int value = HexPairToByte(encoded[i + 1], encoded[i + 2]);
            if (value >= 0) {
                out.push_back(static_cast<char>(value));
                i += 2;
            } else {
                out.push_back(c);
            }
        } else {
            out.push_back(c);
        }
    }
    return out;
}

void ReplaceAll(std::string& text, const std::string& from, const std::string& to) {
    if (from.empty()) return;
    size_t start_pos = 0;
    while ((start_pos = text.find(from, start_pos)) != std::string::npos) {
        text.replace(start_pos, from.length(), to);
        start_pos += to.length();
    }
}

std::string BuildDefaultPageStyle(const PrintOptions& opts) {
    const bool custom_header = opts.enable_header_footer && !opts.custom_header_template.empty();
    const bool custom_footer = opts.enable_header_footer && !opts.custom_footer_template.empty();

    std::string css =
        "@page { size: " + std::string(opts.landscape ? "A4 landscape" : "A4") + ";" +
        " margin: " + MillimetersToCss(opts.margin_top) + "mm " +
        MillimetersToCss(opts.margin_right) + "mm " +
        MillimetersToCss(opts.margin_bottom) + "mm " +
        MillimetersToCss(opts.margin_left) + "mm;";

    if (!opts.enable_header_footer) {
        css += " @top-center { content: none; } @bottom-center { content: none; }";
    } else {
        if (custom_header) {
            css += " @top-center { content: none; }";
        } else {
            css += " @top-center { content: \"__CEF_HEADER_TEXT__\";"
                   " font: 8.5pt sans-serif; color: #444; }";
        }
        if (custom_footer) {
            css += " @bottom-center { content: none; }";
        } else {
            css += " @bottom-center { content: \"PAGE \" counter(page) \" OF \" counter(pages);"
                   " font: 8.5pt sans-serif; color: #444; }";
        }
    }
    css += " }";

    if (opts.enable_header_footer && !custom_header && opts.hide_first_page_header) {
        css += " @page :first { @top-center { content: none; } }";
    }
    return css;
}

std::string BuildHeaderTemplate(const PrintOptions& opts, const MetaFields& meta) {
    if (opts.custom_header_template.empty()) {
        // The default header is rendered from CSS; an empty block keeps
        // CEF from drawing its own default header line.
        return "<div></div>";
    }

    std::string inner = opts.custom_header_template;
    ReplaceAll(inner, "{{title}}", EscapeHtml(meta.title));
    ReplaceAll(inner, "{{author}}", EscapeHtml(meta.author));
    ReplaceAll(inner, "{{published}}", EscapeHtml(meta.published));

    std::string horizontal_padding =
        "padding-left: " + MillimetersToCss(opts.margin_left) + "mm; " +
        "padding-right: " + MillimetersToCss(opts.margin_right) + "mm; ";

    return
        "<div style=\"font-size: 8.5pt; font-family: sans-serif; color: #444; "
        "width: 100%; " + horizontal_padding + "box-sizing: border-box; text-align: center;\">"
        + inner +
        "</div>";
}

std::string BuildFooterTemplate(const PrintOptions& opts) {
    if (!opts.custom_footer_template.empty()) {
        return opts.custom_footer_template;
    }
    // The default footer is rendered from CSS; an empty block keeps CEF
    // from drawing its own default page number.
    return "<div></div>";
}

std::string BuildMetaProbeScript(const PrintOptions& opts) {
    const std::string page_style = BuildDefaultPageStyle(opts);
    const bool has_header_placeholder =
        page_style.find("__CEF_HEADER_TEXT__") != std::string::npos;
    const std::string style_css = EscapeJsString(page_style);

    std::string header_fill;
    if (has_header_placeholder) {
        header_fill =
            "    css = css.split('__CEF_HEADER_TEXT__').join(headerText.replace(/\\\\/g, '\\\\\\\\')"
            ".replace(/\"/g, '\\\\\"').replace(/[\\r\\n]+/g, ' '));\n";
    }

    return
        "(function() {\n"
        "  var title = '', author = '', published = '';\n"
        "  try {\n"
        "    function getMeta(selectors) {\n"
        "      for (var i = 0; i < selectors.length; i++) {\n"
        "        var el = document.querySelector(selectors[i]);\n"
        "        if (el) {\n"
        "          var val = el.getAttribute('content') || el.getAttribute('datetime') || el.textContent;\n"
        "          if (val && val.trim().length > 0) return val.trim();\n"
        "        }\n"
        "      }\n"
        "      return '';\n"
        "    }\n"
        "    title = document.title ? document.title.trim() : '';\n"
        "    if (!title) title = getMeta(['meta[name=\"title\"]', 'meta[property=\"og:title\"]', 'h1']);\n"
        "    author = getMeta(['meta[name=\"author\" i]', 'meta[property=\"article:author\" i]',"
        " 'meta[name=\"dc.creator\" i]', 'meta[name=\"creator\" i]']);\n"
        "    published = getMeta(['meta[name=\"published\" i]', 'meta[name=\"date\" i]',"
        " 'meta[property=\"article:published_time\" i]', 'meta[name=\"pubdate\" i]',"
        " 'meta[name=\"dc.date\" i]', 'time[datetime]']);\n"
        "  } catch (e) {}\n"
        "  try {\n"
        "    var headerText = '';\n"
        "    if (author) headerText = author;\n"
        "    if (title) { if (headerText) headerText += ', '; headerText += title.toUpperCase(); }\n"
        "    if (published) { if (headerText) headerText += ' '; headerText += '(' + published + ')'; }\n"
        "    var css = '" + style_css + "';\n" +
        header_fill +
        "    var style = document.createElement('style');\n"
        "    style.textContent = css;\n"
        "    (document.head || document.documentElement).appendChild(style);\n"
        "  } catch (e) {}\n"
        "  console.log('" + std::string(kMetaMessagePrefix) + "' + encodeURIComponent(title) + '|' +"
        " encodeURIComponent(author) + '|' + encodeURIComponent(published));\n"
        "})();";
}

bool ParseMetaMessage(const std::string& message, MetaFields& meta) {
    std::string prefix = kMetaMessagePrefix;
    if (!StartsWith(message, prefix)) {
        return false;
    }
    std::string payload = message.substr(prefix.size());
    size_t p1 = payload.find('|');
    size_t p2 = (p1 != std::string::npos) ? payload.find('|', p1 + 1) : std::string::npos;

    std::string raw_title = (p1 != std::string::npos) ? payload.substr(0, p1) : payload;
    std::string raw_author = (p1 == std::string::npos)
                                 ? ""
                                 : (p2 == std::string::npos ? payload.substr(p1 + 1)
                                                            : payload.substr(p1 + 1, p2 - p1 - 1));
    std::string raw_published = (p2 != std::string::npos) ? payload.substr(p2 + 1) : "";

    meta.title = DecodeURIComponent(raw_title);
    meta.author = DecodeURIComponent(raw_author);
    meta.published = DecodeURIComponent(raw_published);
    return true;
}

bool ParseArguments(int argc, char* argv[], PrintOptions& opts, std::string& error) {
    if (argc < 2 || StartsWith(argv[1], "--")) {
        error = "the input document argument is required";
        return false;
    }

    opts.target_url = argv[1];

    int opt_start_idx = 2;
    if (argc >= 3 && !StartsWith(argv[2], "--")) {
        opts.output_pdf = argv[2];
        opt_start_idx = 3;
    } else {
        opts.output_pdf = DeriveOutputPdfPath(opts.target_url);
    }

    for (int i = opt_start_idx; i < argc; ++i) {
        std::string arg = argv[i];
        auto require_value = [&](const char* flag, double& target) -> bool {
            if (i + 1 >= argc) {
                error = std::string("unknown or incomplete argument: ") + flag;
                return false;
            }
            if (!ParseMillimeters(argv[++i], target)) {
                error = std::string("invalid value for ") + flag;
                return false;
            }
            return true;
        };

        if (arg == "--portrait") {
            opts.landscape = false;
        } else if (arg == "--landscape") {
            opts.landscape = true;
        } else if (arg == "--no-margins") {
            opts.margin_top = 0.0;
            opts.margin_bottom = 0.0;
            opts.margin_left = 0.0;
            opts.margin_right = 0.0;
        } else if (arg == "--margin") {
            double val = 0.0;
            if (!require_value("--margin", val)) return false;
            opts.margin_top = val;
            opts.margin_bottom = val;
            opts.margin_left = val;
            opts.margin_right = val;
        } else if (arg == "--margin-top") {
            if (!require_value("--margin-top", opts.margin_top)) return false;
        } else if (arg == "--margin-bottom") {
            if (!require_value("--margin-bottom", opts.margin_bottom)) return false;
        } else if (arg == "--margin-left") {
            if (!require_value("--margin-left", opts.margin_left)) return false;
        } else if (arg == "--margin-right") {
            if (!require_value("--margin-right", opts.margin_right)) return false;
        } else if (arg == "--show-first-header") {
            opts.hide_first_page_header = false;
        } else if (arg == "--no-header-footer") {
            opts.enable_header_footer = false;
        } else if (arg == "--header") {
            if (i + 1 >= argc) {
                error = "unknown or incomplete argument: --header";
                return false;
            }
            opts.enable_header_footer = true;
            opts.custom_header_template = argv[++i];
        } else if (arg == "--footer") {
            if (i + 1 >= argc) {
                error = "unknown or incomplete argument: --footer";
                return false;
            }
            opts.enable_header_footer = true;
            opts.custom_footer_template = argv[++i];
        } else {
            error = "unknown or incomplete argument: " + arg;
            return false;
        }
    }

    if (opts.margin_top + opts.margin_bottom >= kPaperA4HeightMm) {
        error = "top and bottom margins must sum to less than 297 mm";
        return false;
    }
    if (opts.margin_left + opts.margin_right >= kPaperA4WidthMm) {
        error = "left and right margins must sum to less than 210 mm";
        return false;
    }
    return true;
}

std::string BuildUsage(const std::string& prog_name) {
    std::ostringstream out;
    out << "Usage: " << prog_name << " <URL_or_path.html> [output.pdf] [options]\n"
        << "Sheet format: A4 (210 x 297 mm)\n"
        << "Default margins: 25.4 mm (1 inch) on all four sides\n\n"
        << "Orientation:\n"
        << "  --portrait             Portrait A4 (default)\n"
        << "  --landscape            Landscape A4\n\n"
        << "Page margins (millimeters):\n"
        << "  --margin <mm>          Equal margins on all four sides\n"
        << "  --margin-top <mm>      Top margin (default: 25.4)\n"
        << "  --margin-bottom <mm>   Bottom margin (default: 25.4)\n"
        << "  --margin-left <mm>     Left margin (default: 25.4)\n"
        << "  --margin-right <mm>    Right margin (default: 25.4)\n"
        << "  --no-margins           Print without margins (0 mm on all sides)\n\n"
        << "Headers and footers:\n"
        << "  --show-first-header    Show the header on the first page as well\n"
        << "  --no-header-footer     Disable both the header and the footer\n"
        << "  --header \"<HTML>\"      Custom header template ({{author}}, {{title}}, {{published}})\n"
        << "  --footer \"<HTML>\"      Custom footer template\n"
        << "  --help                 Show this help and exit\n";
    return out.str();
}

}  // namespace cefpdf
