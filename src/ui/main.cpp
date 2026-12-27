#include <windows.h>
#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>

#include <condition_variable>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "common/mini_json.hpp"
#include "common/path_util.hpp"
#include "ui/bridge.hpp"
#include "ui/ui_html.hpp"
#include "ui/webview2_min.hpp"

namespace fs = std::filesystem;

namespace {

constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
constexpr UINT kWmRpcReply = WM_APP + 1;

struct AppWindow {
    HWND hwnd{nullptr};
    bridle::wv2::ICoreWebView2Controller* controller{nullptr};
    bridle::wv2::ICoreWebView2* webview{nullptr};
    std::unique_ptr<bridle::ui::CoreBridge> bridge;

    std::mutex rpc_mu;
    std::condition_variable rpc_cv;
    std::deque<std::string> rpc_queue;
    bool rpc_stop{false};
    std::thread rpc_thread;
};

AppWindow g_app;

void start_rpc_worker() {
    g_app.rpc_thread = std::thread([]() {
        for (;;) {
            std::string req;
            {
                std::unique_lock<std::mutex> lk(g_app.rpc_mu);
                g_app.rpc_cv.wait(lk, []() { return g_app.rpc_stop || !g_app.rpc_queue.empty(); });
                if (g_app.rpc_stop && g_app.rpc_queue.empty()) break;
                req = std::move(g_app.rpc_queue.front());
                g_app.rpc_queue.pop_front();
            }
            if (!g_app.bridge) continue;
            std::string resp_u8 = g_app.bridge->handle_message(req);
            auto* resp_w = new std::wstring(bridle::utf8_to_wide(resp_u8));
            if (!g_app.hwnd || !PostMessageW(g_app.hwnd, kWmRpcReply, 0, reinterpret_cast<LPARAM>(resp_w))) {
                delete resp_w;
            }
        }
    });
}

void stop_rpc_worker() {
    {
        std::lock_guard<std::mutex> lk(g_app.rpc_mu);
        g_app.rpc_stop = true;
    }
    g_app.rpc_cv.notify_all();
    if (g_app.rpc_thread.joinable()) g_app.rpc_thread.join();
}

bool is_ui_thread_only_action(const std::string& req_u8) {
    return req_u8.find("\"pickFolder\"") != std::string::npos ||
           req_u8.find("\"pickExe\"") != std::string::npos;
}

bool is_system_dark_mode() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD val = 1;
    DWORD cb = sizeof(val);
    RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr, reinterpret_cast<BYTE*>(&val), &cb);
    RegCloseKey(hKey);
    return val == 0;
}

void apply_titlebar_theme(HWND hwnd) {
    BOOL dark = is_system_dark_mode() ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, kDwmwaUseImmersiveDarkMode, &dark, sizeof(dark));
}

void resize_webview(HWND hwnd) {
    if (!g_app.controller) return;
    RECT rc{};
    GetClientRect(hwnd, &rc);
    g_app.controller->put_Bounds(rc);
}

std::wstring get_self_dir() {
    wchar_t buf[MAX_PATH * 2]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if (n == 0 || n >= std::size(buf)) return L".";
    return fs::path(std::wstring(buf, n)).parent_path().wstring();
}

std::wstring get_webview_user_data_dir() {
    wchar_t lad[MAX_PATH * 2]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", lad, static_cast<DWORD>(std::size(lad)));
    if (n > 0 && n < std::size(lad)) {
        return (fs::path(std::wstring(lad, n)) / L"Bridle" / L"WebView2").wstring();
    }
    wchar_t tmp[MAX_PATH * 2]{};
    GetTempPathW(static_cast<DWORD>(std::size(tmp)), tmp);
    return (fs::path(tmp) / L"BridleWebView2").wstring();
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_SIZE:
        resize_webview(hwnd);
        return 0;

    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        mmi->ptMinTrackSize.x = 920;
        mmi->ptMinTrackSize.y = 620;
        return 0;
    }

    case WM_SETTINGCHANGE:
        apply_titlebar_theme(hwnd);
        return 0;

    case WM_DROPFILES: {
        HDROP hDrop = reinterpret_cast<HDROP>(wParam);
        wchar_t path[MAX_PATH * 2]{};
        if (DragQueryFileW(hDrop, 0, path, static_cast<UINT>(std::size(path))) > 0 && g_app.webview) {
            std::wstring resolved = bridle::ui::CoreBridge::resolve_dropped_path(path);
            bridle::json::Object ev;
            ev["event"] = "droppedPath";
            ev["path"] = bridle::wide_to_utf8(resolved);
            std::wstring json_w = bridle::utf8_to_wide(bridle::json::dump(bridle::json::Value(std::move(ev))));
            g_app.webview->PostWebMessageAsJson(json_w.c_str());
        }
        DragFinish(hDrop);
        return 0;
    }

    case kWmRpcReply: {
        auto* resp_w = reinterpret_cast<std::wstring*>(lParam);
        if (resp_w) {
            if (g_app.webview) {
                g_app.webview->PostWebMessageAsJson(resp_w->c_str());
            }
            delete resp_w;
        }
        return 0;
    }

    case WM_DESTROY:
        if (g_app.controller) {
            g_app.controller->Close();
            g_app.controller->Release();
            g_app.controller = nullptr;
        }
        if (g_app.webview) {
            g_app.webview->Release();
            g_app.webview = nullptr;
        }
        PostQuitMessage(0);
        return 0;

    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

void init_webview(HWND hwnd) {
    auto* env_handler = new bridle::wv2::EnvCompletedHandler(
        [hwnd](HRESULT hr, bridle::wv2::ICoreWebView2Environment* env) -> HRESULT {
            if (FAILED(hr) || !env) {
                MessageBoxW(
                    hwnd,
                    L"未能初始化 Microsoft Edge WebView2 运行时。\n\n"
                    L"请先安装 Microsoft Edge WebView2 Evergreen Runtime，或直接使用命令行 bridle.exe。",
                    L"Bridle",
                    MB_OK | MB_ICONERROR);
                PostQuitMessage(1);
                return hr;
            }
            auto* ctrl_handler = new bridle::wv2::CtrlCompletedHandler(
                [hwnd](HRESULT chr, bridle::wv2::ICoreWebView2Controller* ctrl) -> HRESULT {
                    if (FAILED(chr) || !ctrl) {
                        PostQuitMessage(1);
                        return chr;
                    }
                    g_app.controller = ctrl;
                    g_app.controller->AddRef();

                    bridle::wv2::ICoreWebView2* wv = nullptr;
                    if (SUCCEEDED(ctrl->get_CoreWebView2(&wv)) && wv) {
                        g_app.webview = wv;

                        bridle::wv2::ICoreWebView2Settings* settings = nullptr;
                        if (SUCCEEDED(wv->get_Settings(&settings)) && settings) {
                            settings->put_AreDefaultContextMenusEnabled(FALSE);
                            settings->put_AreDevToolsEnabled(FALSE);
                            settings->put_IsStatusBarEnabled(FALSE);
                            settings->put_IsZoomControlEnabled(FALSE);
                            settings->Release();
                        }

                        bridle::wv2::EventRegistrationToken tok{};
                        auto* msg_handler = new bridle::wv2::WebMessageHandler(
                            [](bridle::wv2::ICoreWebView2* sender,
                               bridle::wv2::ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                                LPWSTR raw = nullptr;
                                if (SUCCEEDED(args->TryGetWebMessageAsString(&raw)) && raw) {
                                    std::string req_u8 = bridle::wide_to_utf8(raw);
                                    CoTaskMemFree(raw);
                                    if (is_ui_thread_only_action(req_u8)) {
                                        std::string resp_u8 = g_app.bridge->handle_message(req_u8);
                                        std::wstring resp_w = bridle::utf8_to_wide(resp_u8);
                                        sender->PostWebMessageAsJson(resp_w.c_str());
                                    } else {
                                        {
                                            std::lock_guard<std::mutex> lk(g_app.rpc_mu);
                                            g_app.rpc_queue.push_back(std::move(req_u8));
                                        }
                                        g_app.rpc_cv.notify_one();
                                    }
                                }
                                return S_OK;
                            });
                        wv->add_WebMessageReceived(msg_handler, &tok);
                        msg_handler->Release();

                        resize_webview(hwnd);
                        ctrl->put_IsVisible(TRUE);

                        std::wstring html_w = bridle::utf8_to_wide(bridle::ui::get_ui_html());
                        wv->NavigateToString(html_w.c_str());
                    }
                    return S_OK;
                });
            HRESULT rc = env->CreateCoreWebView2Controller(hwnd, ctrl_handler);
            ctrl_handler->Release();
            return rc;
        });

    HRESULT hr = bridle::wv2::create_environment(get_webview_user_data_dir(), env_handler);
    env_handler->Release();
    if (FAILED(hr)) {
        MessageBoxW(
            hwnd,
            L"未检测到本机 Microsoft Edge WebView2 运行时。\n\n"
            L"请安装 Microsoft Edge WebView2 Evergreen Runtime，或直接使用 bridle.exe。",
            L"Bridle",
            MB_OK | MB_ICONERROR);
        PostQuitMessage(1);
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    const wchar_t* kClassName = L"BridleConfigWindow";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    int w = 1120, h = 720;
    int sx = GetSystemMetrics(SM_CXSCREEN);
    int sy = GetSystemMetrics(SM_CYSCREEN);
    int x = (sx > w) ? (sx - w) / 2 : CW_USEDEFAULT;
    int y = (sy > h) ? (sy - h) / 2 : CW_USEDEFAULT;

    HWND hwnd = CreateWindowExW(
        0, kClassName, L"Bridle",
        WS_OVERLAPPEDWINDOW,
        x, y, w, h,
        nullptr, nullptr, hInstance, nullptr);
    if (!hwnd) {
        CoUninitialize();
        return 1;
    }

    g_app.hwnd = hwnd;
    g_app.bridge = std::make_unique<bridle::ui::CoreBridge>(hwnd, get_self_dir());
    start_rpc_worker();

    apply_titlebar_theme(hwnd);
    DragAcceptFiles(hwnd, TRUE);
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    init_webview(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    stop_rpc_worker();
    g_app.bridge.reset();
    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
