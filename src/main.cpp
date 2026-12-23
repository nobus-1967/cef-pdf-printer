/**
 * @file main.cpp
 * @brief Entry point of the cef-pdf-printer CLI: CEF bootstrap, browser
 *        client that renders the input document and writes it to A4 PDF.
 */

#include <iostream>
#include <limits.h>
#include <string>
#include <unistd.h>

#include <libgen.h>

#include "core.h"

#include "include/cef_app.h"
#include "include/cef_browser.h"
#include "include/cef_client.h"
#include "include/cef_command_line.h"
#include "include/wrapper/cef_helpers.h"

namespace {

/**
 * @brief Returns the directory that contains the running executable.
 *
 * The value is resolved through `/proc/self/exe`, so symlinks are
 * followed and the CEF resources stored next to the binary are found.
 *
 * @return absolute directory path, or `.` when it cannot be determined.
 */
std::string GetExecutableDir() {
    char result[PATH_MAX];
    // Read at most PATH_MAX - 1 bytes so that the terminating NUL written
    // below always stays inside the buffer.
    ssize_t count = readlink("/proc/self/exe", result, PATH_MAX - 1);
    if (count != -1) {
        result[count] = '\0';
        return std::string(dirname(result));
    }
    return ".";
}

/**
 * @brief Callback that finalizes a `PrintToPDF` request.
 *
 * Reports the outcome on the console, records write failures in the
 * owner's status flag and stops the CEF message loop so the process can
 * shut down.
 */
class PdfPrintCallback : public CefPdfPrintCallback {
public:
    /**
     * @brief Binds the callback to the failure flag of its owner.
     *
     * @param failed set to true when the PDF could not be written.
     */
    explicit PdfPrintCallback(bool* failed) : failed_(failed) {}

    /**
     * @brief Handles the completion of a PDF write operation.
     *
     * @param path destination path reported by CEF.
     * @param ok true when the PDF file was written successfully.
     */
    void OnPdfPrintFinished(const CefString& path, bool ok) override {
        CEF_REQUIRE_UI_THREAD();
        if (ok) {
            std::cout << "PDF saved: " << path.ToString() << std::endl;
        } else {
            *failed_ = true;
            std::cerr << "Failed to save PDF: " << path.ToString() << std::endl;
        }
        CefQuitMessageLoop();
    }

private:
    /** Failure flag shared with the owning client. */
    bool* failed_;

    IMPLEMENT_REFCOUNTING(PdfPrintCallback);
};

/**
 * @brief Minimal off-screen render handler required by windowless mode.
 *
 * Reports a fixed view rectangle and discards painted frames: the utility
 * never displays anything and only needs a valid view for the print
 * pipeline.
 */
class PdfRenderHandler : public CefRenderHandler {
public:
    /**
     * @brief Reports the fixed size of the off-screen view.
     *
     * @param browser browser requesting the view rectangle.
     * @param rect receives the view rectangle in device independent pixels.
     */
    void GetViewRect(CefRefPtr<CefBrowser>, CefRect& rect) override {
        rect = CefRect(0, 0, kViewWidth, kViewHeight);
    }

    /**
     * @brief Discards painted frames.
     *
     * @param browser browser that produced the frame.
     * @param type painted element type, view or popup.
     * @param dirtyRects rectangles that changed since the previous frame.
     * @param buffer BGRA pixel data of the whole image.
     * @param width frame width in pixels.
     * @param height frame height in pixels.
     */
    void OnPaint(CefRefPtr<CefBrowser>,
                 PaintElementType,
                 const RectList&,
                 const void*,
                 int,
                 int) override {}

private:
    /** Width of the off-screen view in device independent pixels. */
    static constexpr int kViewWidth = 1024;

    /** Height of the off-screen view in device independent pixels. */
    static constexpr int kViewHeight = 768;

    IMPLEMENT_REFCOUNTING(PdfRenderHandler);
};

/**
 * @brief Browser client that drives the print pipeline.
 *
 * Waits for the main frame to load, runs the metadata probe script,
 * receives the probe result through the display handler and starts the
 * PDF printing with the configured options.
 */
class PdfClient : public CefClient, public CefLoadHandler {
public:
    /**
     * @brief Constructs the client with the parsed printing options.
     *
     * @param opts printing options collected from the command line.
     */
    explicit PdfClient(const cefpdf::PrintOptions& opts) : opts_(opts) {}

    /**
     * @brief Registers this object as the load handler of the browser.
     *
     * @return pointer to this instance.
     */
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }

    /**
     * @brief Provides the off-screen render handler required in windowless mode.
     *
     * @return render handler owned by this client.
     */
    CefRefPtr<CefRenderHandler> GetRenderHandler() override { return render_handler_; }

    /**
     * @brief Starts the metadata probe once the main frame has loaded.
     *
     * Non-main frames are ignored. The probe script collects the document
     * metadata, injects the `@page` CSS rule implementing the sheet size,
     * margins and default margin boxes, and reports the metadata back
     * through the console, which triggers the print job.
     *
     * @param browser browser that finished loading, unused.
     * @param frame frame that finished loading.
     * @param httpStatusCode HTTP status of the load, unused.
     */
    void OnLoadEnd(CefRefPtr<CefBrowser>,
                   CefRefPtr<CefFrame> frame,
                   int) override {
        CEF_REQUIRE_UI_THREAD();
        if (!frame->IsMain()) {
            return;
        }
        frame->ExecuteJavaScript(cefpdf::BuildMetaProbeScript(opts_), frame->GetURL(), 0);
    }

    /**
     * @brief Provides the handler that captures metadata console messages.
     *
     * @return display handler owned by this client.
     */
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return display_handler_; }

    /**
     * @brief Reports page load failures and stops the message loop.
     *
     * Aborted loads (for example navigation cancellations) are ignored.
     * Any other failure marks the client as failed so that `main` exits
     * with a non-zero status.
     *
     * @param browser browser whose frame failed to load.
     * @param frame frame that failed to load.
     * @param errorCode CEF error code.
     * @param errorText human-readable error description.
     * @param failedUrl URL that failed to load.
     */
    void OnLoadError(CefRefPtr<CefBrowser>,
                     CefRefPtr<CefFrame>,
                     ErrorCode errorCode,
                     const CefString& errorText,
                     const CefString& failedUrl) override {
        CEF_REQUIRE_UI_THREAD();
        if (errorCode == ERR_ABORTED) {
            return;
        }
        failed_ = true;
        std::cerr << "Page load error (" << errorCode << "): "
                  << errorText.ToString() << " [" << failedUrl.ToString() << "]" << std::endl;
        CefQuitMessageLoop();
    }

    /**
     * @brief Launches the A4 PDF printing for the loaded page.
     *
     * Fills `CefPdfPrintSettings` from the stored options: A4 paper size
     * converted to inches and custom margins converted to inches. The
     * default header and footer are produced by the injected CSS margin
     * boxes, so the CEF header/footer templates are only enabled when at
     * least one custom template was supplied; the missing side then
     * receives an empty block to suppress CEF's own defaults. The method
     * is idempotent, only the first call starts a print job.
     *
     * @param browser browser hosting the rendered document.
     * @param meta_title document title reported by the probe.
     * @param meta_author document author reported by the probe.
     * @param meta_published publication date reported by the probe.
     */
    void StartPrint(CefRefPtr<CefBrowser> browser,
                    const std::string& meta_title,
                    const std::string& meta_author,
                    const std::string& meta_published) {
        CEF_REQUIRE_UI_THREAD();
        if (print_started_) {
            return;
        }
        print_started_ = true;

        cefpdf::MetaFields meta;
        meta.title = meta_title;
        meta.author = meta_author;
        meta.published = meta_published;

        CefPdfPrintSettings settings;
        settings.print_background = true;
        settings.landscape = opts_.landscape;

        settings.prefer_css_page_size = false;
        settings.paper_width = cefpdf::kPaperA4WidthIn;
        settings.paper_height = cefpdf::kPaperA4HeightIn;

        settings.margin_type = PDF_PRINT_MARGIN_CUSTOM;
        settings.margin_top = opts_.margin_top / cefpdf::kMmPerInch;
        settings.margin_bottom = opts_.margin_bottom / cefpdf::kMmPerInch;
        settings.margin_left = opts_.margin_left / cefpdf::kMmPerInch;
        settings.margin_right = opts_.margin_right / cefpdf::kMmPerInch;

        const bool custom_templates =
            !opts_.custom_header_template.empty() || !opts_.custom_footer_template.empty();
        if (opts_.enable_header_footer && custom_templates) {
            settings.display_header_footer = true;
            CefString(&settings.header_template) = cefpdf::BuildHeaderTemplate(opts_, meta);
            CefString(&settings.footer_template) = cefpdf::BuildFooterTemplate(opts_);
        } else {
            settings.display_header_footer = false;
        }

        browser->GetHost()->PrintToPDF(opts_.output_pdf, settings,
                                       new PdfPrintCallback(&failed_));
    }

    /**
     * @brief Reports whether the print pipeline failed.
     *
     * Set on page load errors and on failed PDF writes; consumed by
     * `main` to choose the process exit code.
     *
     * @return true when an error occurred.
     */
    bool failed() const { return failed_; }

    /**
     * @brief Display handler that intercepts the metadata probe message.
     *
     * Parses `__CEF_META__` console messages and forwards the decoded
     * metadata to the owning client to start the print job.
     */
    class MetaDisplayHandler : public CefDisplayHandler {
    public:
        /**
         * @brief Binds the handler to its owning client.
         *
         * @param owner client that receives the parsed metadata.
         */
        explicit MetaDisplayHandler(PdfClient* owner) : owner_(owner) {}

        /**
         * @brief Captures console messages carrying document metadata.
         *
         * @param browser browser that produced the message.
         * @param level console message severity.
         * @param message raw console message text.
         * @param source source location of the message.
         * @param line line number of the message.
         * @return true when the message was consumed as metadata.
         */
        bool OnConsoleMessage(CefRefPtr<CefBrowser> browser,
                              cef_log_severity_t,
                              const CefString& message,
                              const CefString&,
                              int) override {
            CEF_REQUIRE_UI_THREAD();
            cefpdf::MetaFields meta;
            if (cefpdf::ParseMetaMessage(message.ToString(), meta)) {
                owner_->StartPrint(browser, meta.title, meta.author, meta.published);
                return true;
            }
            return false;
        }

    private:
        PdfClient* owner_;
        IMPLEMENT_REFCOUNTING(MetaDisplayHandler);
    };

    /**
     * @brief Creates the display and render handlers used by this client.
     */
    void InitHandlers() {
        display_handler_ = new MetaDisplayHandler(this);
        render_handler_ = new PdfRenderHandler();
    }

private:
    cefpdf::PrintOptions opts_;
    bool print_started_ = false;
    bool failed_ = false;
    CefRefPtr<MetaDisplayHandler> display_handler_;
    CefRefPtr<PdfRenderHandler> render_handler_;
    IMPLEMENT_REFCOUNTING(PdfClient);
};

/**
 * @brief CEF application that applies the sandbox and GPU switches.
 *
 * The switches are appended for the browser process and for every
 * subprocess spawned from this binary.
 */
class PdfApp : public CefApp {
public:
    /**
     * @brief Appends the command line switches used by the printer.
     *
     * @param process_type type of the process being launched.
     * @param command_line command line that will be used to start it.
     */
    void OnBeforeCommandLineProcessing(
        const CefString&,
        CefRefPtr<CefCommandLine> command_line) override {
        command_line->AppendSwitch("no-sandbox");
        command_line->AppendSwitch("disable-gpu");
        command_line->AppendSwitch("disable-dev-shm-usage");
    }

private:
    IMPLEMENT_REFCOUNTING(PdfApp);
};

/**
 * @brief Prints the usage text to the standard output.
 *
 * @param prog_name program name as invoked by the user.
 */
void PrintUsage(const char* prog_name) {
    std::cout << cefpdf::BuildUsage(prog_name);
}

}  // namespace

/**
 * @brief Program entry point.
 *
 * Handles CEF subprocess execution, parses the command line, resolves the
 * input path, initializes CEF in windowless mode and runs the browser
 * until the PDF has been written.
 *
 * @param argc argument count.
 * @param argv argument vector.
 * @return 0 on success, 1 on usage, initialization, page load or PDF write
 *         errors; subprocess roles terminate through `_exit` with the CEF
 *         exit code.
 */
int main(int argc, char* argv[]) {
    CefMainArgs main_args(argc, argv);
    CefRefPtr<PdfApp> app(new PdfApp());

    int exit_code = CefExecuteProcess(main_args, app, nullptr);
    if (exit_code >= 0) {
        // Exit without unwinding main: zygote-spawned CEF subprocesses are
        // forked without exec and Chromium regenerates the stack canary in
        // the child (--change-stack-guard-on-fork), which would trip the
        // stack-protector check of this frame inherited from the parent.
        _exit(exit_code);
    }

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            PrintUsage(argv[0]);
            return 0;
        }
    }

    cefpdf::PrintOptions opts;
    std::string error;
    if (!cefpdf::ParseArguments(argc, argv, opts, error)) {
        std::cerr << "Error: " << error << "\n\n" << cefpdf::BuildUsage(argv[0]) << std::endl;
        return 1;
    }

    if (opts.target_url.find("://") == std::string::npos) {
        char abs_path[PATH_MAX];
        if (realpath(opts.target_url.c_str(), abs_path) == nullptr) {
            std::cerr << "Error: input file not found: " << opts.target_url << std::endl;
            return 1;
        }
        opts.target_url = std::string("file://") + abs_path;
    }

    std::string exe_dir = GetExecutableDir();

    CefSettings settings;
    settings.no_sandbox = true;
    settings.windowless_rendering_enabled = true;
    settings.log_severity = LOGSEVERITY_ERROR;

    CefString(&settings.resources_dir_path) = exe_dir;
    CefString(&settings.locales_dir_path) = exe_dir + "/locales";

    if (!CefInitialize(main_args, settings, app, nullptr)) {
        std::cerr << "Failed to initialize CEF." << std::endl;
        return 1;
    }

    CefWindowInfo window_info;
    window_info.SetAsWindowless(0);

    CefBrowserSettings browser_settings;
    CefRefPtr<PdfClient> client(new PdfClient(opts));
    client->InitHandlers();

    CefBrowserHost::CreateBrowser(window_info, client, opts.target_url, browser_settings, nullptr, nullptr);

    CefRunMessageLoop();
    CefShutdown();

    return client->failed() ? 1 : 0;
}
