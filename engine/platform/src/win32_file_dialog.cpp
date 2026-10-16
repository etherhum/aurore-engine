#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define UNICODE
#define _UNICODE
#include <windows.h>

#include <aurore/core/logging.hpp>
#include <aurore/platform/file_dialog.hpp>

#include <shobjidl.h>
#include <system_error>
#include <vector>
#include <wrl/client.h>

namespace aurore::platform {

namespace {

using Microsoft::WRL::ComPtr;

std::wstring to_wide(std::string_view utf8) {
    if (utf8.empty()) {
        return {};
    }
    const int size =
        MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), size);
    return wide;
}

[[nodiscard]] unsigned long code(HRESULT hr) {
    return static_cast<unsigned long>(hr);
}

// Balances one successful CoInitializeEx. RPC_E_CHANGED_MODE means the thread
// already runs COM in another apartment model: usable, but not ours to undo.
class ComApartment {
public:
    ComApartment() : result_(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {}
    ~ComApartment() {
        if (SUCCEEDED(result_)) {
            CoUninitialize();
        }
    }
    ComApartment(const ComApartment&) = delete;
    ComApartment& operator=(const ComApartment&) = delete;
    ComApartment(ComApartment&&) = delete;
    ComApartment& operator=(ComApartment&&) = delete;

    [[nodiscard]] bool usable() const {
        return SUCCEEDED(result_) || result_ == RPC_E_CHANGED_MODE;
    }
    [[nodiscard]] HRESULT result() const {
        return result_;
    }

private:
    HRESULT result_;
};

struct DialogArgs {
    HWND parent = nullptr;
    std::wstring title;
    std::vector<FileFilter> filters;
    std::filesystem::path initial_dir;
    bool save = false;
    std::wstring default_name;
    std::wstring default_extension;
};

// Setters whose failure still leaves a usable dialog: logged, never fatal.
void warn_if_failed(HRESULT hr, const char* what) {
    if (FAILED(hr)) {
        AURORE_LOG_WARN("Platform", "File dialog: {} failed (HRESULT={:#010x})", what, code(hr));
    }
}

[[nodiscard]] bool apply_options(IFileDialog& dialog, bool save) {
    FILEOPENDIALOGOPTIONS options = 0;
    HRESULT hr = dialog.GetOptions(&options);
    if (SUCCEEDED(hr)) {
        // NOCHANGEDIR: the editor's relative paths (imgui.ini, dock settings) must not follow
        // the folder the user browsed to.
        options |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR;
        options |= save ? FOS_OVERWRITEPROMPT : FOS_FILEMUSTEXIST;
        hr = dialog.SetOptions(options);
    }
    if (FAILED(hr)) {
        AURORE_LOG_ERROR("Platform", "File dialog: option setup failed (HRESULT={:#010x})",
                         code(hr));
        return false;
    }
    return true;
}

// Owns the UTF-16 filter strings the COMDLG_FILTERSPEC array points at; kept
// alive for the whole modal call so the dialog never reads freed text.
class FilterSpecs {
public:
    explicit FilterSpecs(const std::vector<FileFilter>& filters) {
        names_.reserve(filters.size());
        patterns_.reserve(filters.size());
        specs_.reserve(filters.size());
        for (const FileFilter& filter : filters) {
            names_.push_back(to_wide(filter.name));
            patterns_.push_back(to_wide(filter.pattern));
            specs_.push_back(
                {.pszName = names_.back().c_str(), .pszSpec = patterns_.back().c_str()});
        }
    }
    // The specs point into the owned strings: copying or moving would dangle them.
    FilterSpecs(const FilterSpecs&) = delete;
    FilterSpecs& operator=(const FilterSpecs&) = delete;
    FilterSpecs(FilterSpecs&&) = delete;
    FilterSpecs& operator=(FilterSpecs&&) = delete;
    ~FilterSpecs() = default;

    void apply(IFileDialog& dialog) const {
        if (specs_.empty()) {
            return;
        }
        HRESULT hr = dialog.SetFileTypes(static_cast<UINT>(specs_.size()), specs_.data());
        if (SUCCEEDED(hr)) {
            hr = dialog.SetFileTypeIndex(1); // 1-based: the first filter
        }
        warn_if_failed(hr, "filter setup");
    }

private:
    std::vector<std::wstring> names_;
    std::vector<std::wstring> patterns_;
    std::vector<COMDLG_FILTERSPEC> specs_;
};

void apply_location_and_name(IFileDialog& dialog, const DialogArgs& args) {
    std::error_code ec;
    if (!args.initial_dir.empty() && std::filesystem::is_directory(args.initial_dir, ec)) {
        ComPtr<IShellItem> folder;
        HRESULT hr =
            SHCreateItemFromParsingName(args.initial_dir.c_str(), nullptr, IID_PPV_ARGS(&folder));
        if (SUCCEEDED(hr)) {
            hr = dialog.SetFolder(folder.Get());
        }
        warn_if_failed(hr, "initial directory");
    }
    if (args.save && !args.default_name.empty()) {
        warn_if_failed(dialog.SetFileName(args.default_name.c_str()), "SetFileName");
    }
    if (args.save && !args.default_extension.empty()) {
        warn_if_failed(dialog.SetDefaultExtension(args.default_extension.c_str()),
                       "SetDefaultExtension");
    }
}

std::optional<std::filesystem::path> read_result(IFileDialog& dialog) {
    ComPtr<IShellItem> item;
    HRESULT hr = dialog.GetResult(&item);
    PWSTR raw = nullptr;
    if (SUCCEEDED(hr)) {
        hr = item->GetDisplayName(SIGDN_FILESYSPATH, &raw);
    }
    if (FAILED(hr) || raw == nullptr) {
        AURORE_LOG_ERROR("Platform",
                         "File dialog: no file-system path for the selection (HRESULT={:#010x})",
                         code(hr));
        return std::nullopt;
    }
    std::filesystem::path chosen(raw);
    CoTaskMemFree(raw);
    return chosen;
}

// Runs the dialog; every COM object created here is released before the
// caller's ComApartment ends. Returns nullopt on cancel or failure.
std::optional<std::filesystem::path> show_dialog(const DialogArgs& args) {
    ComPtr<IFileDialog> dialog;
    const HRESULT created = args.save
                                ? CoCreateInstance(__uuidof(FileSaveDialog), nullptr,
                                                   CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))
                                : CoCreateInstance(__uuidof(FileOpenDialog), nullptr,
                                                   CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
    if (FAILED(created)) {
        AURORE_LOG_ERROR("Platform", "File dialog: CoCreateInstance failed (HRESULT={:#010x})",
                         code(created));
        return std::nullopt;
    }
    if (!apply_options(*dialog.Get(), args.save)) {
        return std::nullopt;
    }
    if (!args.title.empty()) {
        warn_if_failed(dialog->SetTitle(args.title.c_str()), "SetTitle");
    }
    const FilterSpecs filters(args.filters);
    filters.apply(*dialog.Get());
    apply_location_and_name(*dialog.Get(), args);

    const HRESULT shown = dialog->Show(args.parent);
    if (shown == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
        return std::nullopt;
    }
    if (FAILED(shown)) {
        AURORE_LOG_ERROR("Platform", "File dialog: Show failed (HRESULT={:#010x})", code(shown));
        return std::nullopt;
    }
    return read_result(*dialog.Get());
}

std::optional<std::filesystem::path> run(const Window& parent, std::string_view title,
                                         std::span<const FileFilter> filters,
                                         const std::filesystem::path& initial_dir, bool save,
                                         std::string_view default_name) {
    DialogArgs args;
    args.parent = static_cast<HWND>(parent.native_handle());
    args.title = to_wide(title);
    args.filters = usable_filters(filters);
    args.initial_dir = initial_dir;
    args.save = save;
    args.default_name = to_wide(leaf_file_name(default_name));
    args.default_extension = to_wide(default_extension(filters));

    const ComApartment apartment;
    if (!apartment.usable()) {
        AURORE_LOG_ERROR("Platform", "File dialog: CoInitializeEx failed (HRESULT={:#010x})",
                         code(apartment.result()));
        return std::nullopt;
    }
    return show_dialog(args);
}

} // namespace

std::optional<std::filesystem::path> open_file_dialog(const Window& parent, std::string_view title,
                                                      std::span<const FileFilter> filters,
                                                      const std::filesystem::path& initial_dir) {
    return run(parent, title, filters, initial_dir, false, {});
}

std::optional<std::filesystem::path> save_file_dialog(const Window& parent, std::string_view title,
                                                      std::span<const FileFilter> filters,
                                                      const std::filesystem::path& initial_dir,
                                                      std::string_view default_name) {
    return run(parent, title, filters, initial_dir, true, default_name);
}

} // namespace aurore::platform
