#pragma once

#include <windows.h>
#include <string>

namespace bridle::ui {

class CoreBridge {
public:
    CoreBridge(HWND owner_hwnd, std::wstring self_dir);

    // Handle a JSON RPC message from the WebView2 UI and return a JSON response string.
    std::string handle_message(const std::string& req_json);

    // Resolve a dropped .lnk / file / folder path into a normalized target path.
    static std::wstring resolve_dropped_path(const std::wstring& path);

private:
    struct ExecResult {
        int exit_code{-1};
        std::string stdout_utf8;
    };

    ExecResult run_bridle(const std::wstring& args) const;
    int run_bridle_elevated(const std::wstring& args) const;
    std::wstring pick_folder() const;
    std::wstring pick_executable() const;

    HWND hwnd_{nullptr};
    std::wstring self_dir_;
    std::wstring bridle_exe_;
    std::wstring home_dir_;
    std::wstring rules_dir_;
};

} // namespace bridle::ui
