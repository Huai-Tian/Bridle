#include "ui/bridge.hpp"
#include "common/mini_json.hpp"
#include "common/path_util.hpp"

#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

namespace bridle::ui {

namespace {

std::wstring quote_arg(const std::wstring& arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\"") == std::wstring::npos) {
        return arg;
    }
    std::wstring out = L"\"";
    size_t bs = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') {
            ++bs;
        } else if (c == L'"') {
            out.append(bs * 2 + 1, L'\\');
            out.push_back(L'"');
            bs = 0;
        } else {
            out.append(bs, L'\\');
            out.push_back(c);
            bs = 0;
        }
    }
    out.append(bs * 2, L'\\');
    out.push_back(L'"');
    return out;
}

std::wstring sanitize_rule_id(const std::string& raw) {
    std::wstring w = to_lower_copy(utf8_to_wide(raw));
    std::wstring out;
    for (wchar_t c : w) {
        if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'-' || c == L'_') {
            out.push_back(c);
        } else if (c == L' ') {
            out.push_back(L'-');
        }
    }
    return out;
}

json::Array make_str_array(const json::Value* arr) {
    json::Array out;
    if (!arr || !arr->is_array()) return out;
    for (const auto& item : arr->as_array()) {
        if (item.is_string() && !item.as_string().empty()) {
            out.emplace_back(item.as_string());
        }
    }
    return out;
}

std::string json_err(const std::string& req_id, const std::string& msg) {
    json::Object o;
    o["id"] = req_id;
    o["ok"] = false;
    o["error"] = msg;
    return json::dump(json::Value(std::move(o)));
}

std::string json_ok(const std::string& req_id, json::Value data) {
    json::Object o;
    o["id"] = req_id;
    o["ok"] = true;
    o["data"] = std::move(data);
    return json::dump(json::Value(std::move(o)));
}

} // namespace

CoreBridge::CoreBridge(HWND owner_hwnd, std::wstring self_dir)
    : hwnd_(owner_hwnd), self_dir_(std::move(self_dir)) {
    bridle_exe_ = (fs::path(self_dir_) / L"bridle.exe").wstring();

    wchar_t buf[MAX_PATH * 2]{};
    DWORD n = GetEnvironmentVariableW(L"BRIDLE_HOME", buf, static_cast<DWORD>(std::size(buf)));
    home_dir_ = (n > 0 && n < std::size(buf)) ? std::wstring(buf, n) : self_dir_;
    rules_dir_ = (fs::path(home_dir_) / L"rules").wstring();
}

std::wstring CoreBridge::resolve_dropped_path(const std::wstring& path) {
    if (!ends_with_ci(path, L".lnk")) return path;
    IShellLinkW* psl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                reinterpret_cast<void**>(&psl)))) {
        return path;
    }
    std::wstring resolved = path;
    IPersistFile* ppf = nullptr;
    if (SUCCEEDED(psl->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&ppf)))) {
        if (SUCCEEDED(ppf->Load(path.c_str(), STGM_READ))) {
            wchar_t target[MAX_PATH * 2]{};
            if (SUCCEEDED(psl->GetPath(target, static_cast<int>(std::size(target)), nullptr, 0)) &&
                target[0] != L'\0') {
                resolved = target;
            }
        }
        ppf->Release();
    }
    psl->Release();
    return resolved;
}

CoreBridge::ExecResult CoreBridge::run_bridle(const std::wstring& args) const {
    ExecResult res;
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE hRead = nullptr, hWrite = nullptr;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) return res;
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    std::wstring cmd = quote_arg(bridle_exe_) + L" " + args;
    std::vector<wchar_t> cmd_mut(cmd.begin(), cmd.end());
    cmd_mut.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;
    PROCESS_INFORMATION pi{};

    BOOL ok = CreateProcessW(
        bridle_exe_.c_str(), cmd_mut.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, self_dir_.c_str(), &si, &pi);
    CloseHandle(hWrite);

    if (!ok) {
        CloseHandle(hRead);
        return res;
    }

    char buf[4096];
    DWORD rd = 0;
    while (ReadFile(hRead, buf, sizeof(buf), &rd, nullptr) && rd > 0) {
        res.stdout_utf8.append(buf, rd);
    }
    CloseHandle(hRead);

    WaitForSingleObject(pi.hProcess, 20000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    res.exit_code = static_cast<int>(code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return res;
}

int CoreBridge::run_bridle_elevated(const std::wstring& args) const {
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.hwnd = hwnd_;
    sei.lpVerb = L"runas";
    sei.lpFile = bridle_exe_.c_str();
    sei.lpParameters = args.c_str();
    sei.lpDirectory = self_dir_.c_str();
    sei.nShow = SW_HIDE;

    if (!ShellExecuteExW(&sei)) {
        DWORD e = GetLastError();
        return (e == ERROR_CANCELLED) ? -2 : -1;
    }
    int exit_code = 0;
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 30000);
        DWORD code = 1;
        GetExitCodeProcess(sei.hProcess, &code);
        exit_code = static_cast<int>(code);
        CloseHandle(sei.hProcess);
    }
    return exit_code;
}

std::wstring CoreBridge::pick_folder() const {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IFileOpenDialog, reinterpret_cast<void**>(&dlg)))) {
        return {};
    }
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dlg->SetTitle(L"选择目录");

    std::wstring result;
    if (SUCCEEDED(dlg->Show(hwnd_))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR psz = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &psz)) && psz) {
                result = psz;
                CoTaskMemFree(psz);
            }
            item->Release();
        }
    }
    dlg->Release();
    return result;
}

std::wstring CoreBridge::pick_executable() const {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IFileOpenDialog, reinterpret_cast<void**>(&dlg)))) {
        return {};
    }
    COMDLG_FILTERSPEC filters[] = {
        {L"可执行文件或快捷方式 (*.exe;*.lnk;*.com;*.scr)", L"*.exe;*.lnk;*.com;*.scr"},
        {L"所有文件 (*.*)", L"*.*"}
    };
    dlg->SetFileTypes(static_cast<UINT>(std::size(filters)), filters);
    dlg->SetTitle(L"选择目标程序");

    std::wstring result;
    if (SUCCEEDED(dlg->Show(hwnd_))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR psz = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &psz)) && psz) {
                result = resolve_dropped_path(psz);
                CoTaskMemFree(psz);
            }
            item->Release();
        }
    }
    dlg->Release();
    return result;
}

std::string CoreBridge::handle_message(const std::string& req_json) {
    std::string req_id;
    try {
        auto root = json::parse(req_json);
        if (!root.is_object()) return json_err("", "Invalid request object");
        if (const auto* idv = root.get("id"); idv && idv->is_string()) req_id = idv->as_string();
        const auto* actv = root.get("action");
        if (!actv || !actv->is_string()) return json_err(req_id, "Missing action");
        const std::string& action = actv->as_string();
        const auto* payload = root.get("payload");

        if (action == "getStatus") {
            auto r = run_bridle(L"--json status");
            if (r.stdout_utf8.empty()) {
                return json_err(req_id, "无法调用 bridle.exe（请确认 bridle.exe 与 bridle-ui.exe 在同一目录）");
            }
            return json_ok(req_id, json::parse(r.stdout_utf8));
        }

        if (action == "getStats") {
            auto r = run_bridle(L"--json stats");
            if (r.stdout_utf8.empty()) {
                return json_err(req_id, "读取拦截记录失败");
            }
            return json_ok(req_id, json::parse(r.stdout_utf8));
        }

        if (action == "saveRule") {
            if (!payload || !payload->is_object()) return json_err(req_id, "Missing rule payload");
            const auto* id_val = payload->get("id");
            if (!id_val || !id_val->is_string()) return json_err(req_id, "Missing rule id");
            std::wstring clean_id = sanitize_rule_id(id_val->as_string());
            if (clean_id.empty()) return json_err(req_id, "规则文件名 ID 只能包含字母、数字、- 和 _");

            // Build clean Rule v1 JSON object
            json::Object doc;
            doc["version"] = 1;
            if (const auto* nv = payload->get("name"); nv && nv->is_string() && !nv->as_string().empty()) {
                doc["name"] = nv->as_string();
            } else {
                doc["name"] = wide_to_utf8(clean_id);
            }
            bool enabled = true;
            if (const auto* ev = payload->get("enabled"); ev && ev->is_bool()) enabled = ev->as_bool();
            doc["enabled"] = enabled;

            auto ext_arr = make_str_array(payload->get("extends"));
            if (!ext_arr.empty()) doc["extends"] = std::move(ext_arr);

            auto inc_arr = make_str_array(payload->get("target_include"));
            auto exc_arr = make_str_array(payload->get("target_exclude"));
            if (!inc_arr.empty() || !exc_arr.empty()) {
                json::Object tgt;
                tgt["include"] = std::move(inc_arr);
                if (!exc_arr.empty()) tgt["exclude"] = std::move(exc_arr);
                doc["target"] = std::move(tgt);
            }

            auto set_opt_mode = [&](json::Object& obj, const char* key) {
                if (const auto* mv = payload->get(key); mv && mv->is_string()) {
                    const auto& ms = mv->as_string();
                    if (ms == "blacklist" || ms == "whitelist") obj["mode"] = ms;
                }
            };

            json::Object fs_obj;
            set_opt_mode(fs_obj, "fs_mode");
            fs_obj["hide"] = make_str_array(payload->get("fs_hide"));
            fs_obj["allow"] = make_str_array(payload->get("fs_allow"));

            json::Object proc_obj;
            set_opt_mode(proc_obj, "proc_mode");
            proc_obj["hide"] = make_str_array(payload->get("proc_hide"));
            auto proc_allow_arr = make_str_array(payload->get("proc_allow"));
            if (!proc_allow_arr.empty()) proc_obj["allow"] = std::move(proc_allow_arr);

            json::Object reg_obj;
            set_opt_mode(reg_obj, "reg_mode");
            reg_obj["hide"] = make_str_array(payload->get("reg_hide"));
            auto reg_allow_arr = make_str_array(payload->get("reg_allow"));
            if (!reg_allow_arr.empty()) reg_obj["allow"] = std::move(reg_allow_arr);

            json::Object fp_obj;
            auto put_fp = [&](const char* payload_key, const char* json_key) {
                if (const auto* v = payload->get(payload_key); v && v->is_string() && !v->as_string().empty()) {
                    fp_obj[json_key] = v->as_string();
                }
            };
            put_fp("reg_fake_machine_guid", "machine_guid");
            put_fp("reg_fake_product_id", "product_id");
            put_fp("fp_volume_serial", "volume_serial");
            put_fp("fp_computer_name", "computer_name");
            put_fp("net_fake_mac", "mac");
            bool has_fp = !fp_obj.empty();

            json::Object net_obj;
            auto adapters_arr = make_str_array(payload->get("net_hide_adapters"));
            json::Array ports_arr;
            if (const auto* pa = payload->get("net_hide_ports"); pa && pa->is_array()) {
                for (const auto& it : pa->as_array()) {
                    if (it.is_int() && it.as_int() >= 1 && it.as_int() <= 65535) {
                        ports_arr.emplace_back(it.as_int());
                    }
                }
            }
            std::optional<bool> mask_mac, hide_arp, hide_lan, hide_proxy;
            if (const auto* v = payload->get("net_mask_mac"); v && v->is_bool()) mask_mac = v->as_bool();
            if (const auto* v = payload->get("net_hide_arp"); v && v->is_bool()) hide_arp = v->as_bool();
            if (const auto* v = payload->get("net_hide_lan"); v && v->is_bool()) hide_lan = v->as_bool();
            if (const auto* v = payload->get("net_hide_proxy"); v && v->is_bool()) hide_proxy = v->as_bool();
            bool has_net = !adapters_arr.empty() || !ports_arr.empty() ||
                           mask_mac.has_value() || hide_arp.has_value() ||
                           hide_lan.has_value() || hide_proxy.has_value();
            if (has_net) {
                if (!adapters_arr.empty()) net_obj["hide_adapters"] = std::move(adapters_arr);
                if (!ports_arr.empty()) net_obj["hide_ports"] = std::move(ports_arr);
                if (mask_mac.has_value()) net_obj["mask_mac"] = *mask_mac;
                if (hide_arp.has_value()) net_obj["hide_arp"] = *hide_arp;
                if (hide_lan.has_value()) net_obj["hide_lan"] = *hide_lan;
                if (hide_proxy.has_value()) net_obj["hide_proxy"] = *hide_proxy;
            }

            json::Object res_obj;
            res_obj["fs"] = std::move(fs_obj);
            res_obj["process"] = std::move(proc_obj);
            res_obj["registry"] = std::move(reg_obj);
            if (has_fp) res_obj["fingerprint"] = std::move(fp_obj);
            if (has_net) res_obj["network"] = std::move(net_obj);
            doc["restrict"] = std::move(res_obj);

            std::string dumped = json::dump(json::Value(std::move(doc)), 2) + "\n";

            // Validate with bridle.exe BEFORE touching rules/<id>.json!
            wchar_t tmp_dir[MAX_PATH]{};
            GetTempPathW(static_cast<DWORD>(std::size(tmp_dir)), tmp_dir);
            fs::path tmp_file = fs::path(tmp_dir) / (L"bridle_validate_" + clean_id + L".json");
            {
                std::ofstream f(tmp_file, std::ios::binary | std::ios::trunc);
                if (!f) return json_err(req_id, "无法创建临时校验文件");
                f.write(dumped.data(), static_cast<std::streamsize>(dumped.size()));
            }

            auto vr = run_bridle(L"--json validate " + quote_arg(tmp_file.wstring()));
            std::error_code ec;
            fs::remove(tmp_file, ec);

            if (vr.exit_code != 0) {
                std::string msg = "规则校验失败";
                try {
                    auto vj = json::parse(vr.stdout_utf8);
                    if (const auto* errs = vj.get("errors"); errs && errs->is_array() && !errs->as_array().empty()) {
                        msg = errs->as_array()[0].as_string();
                    }
                } catch (...) {
                    if (!vr.stdout_utf8.empty()) msg = vr.stdout_utf8;
                }
                return json_err(req_id, msg);
            }

            fs::create_directories(fs::path(rules_dir_), ec);
            fs::path dest = fs::path(rules_dir_) / (clean_id + L".json");
            fs::path tmp_dest = dest;
            tmp_dest += L".tmp";
            {
                std::ofstream f(tmp_dest, std::ios::binary | std::ios::trunc);
                if (!f) return json_err(req_id, "无法写入规则文件: " + wide_to_utf8(dest.wstring()));
                f.write(dumped.data(), static_cast<std::streamsize>(dumped.size()));
            }
            MoveFileExW(tmp_dest.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);

            // If renamed from an old_id, remove old file cleanly
            if (const auto* oldv = payload->get("old_id"); oldv && oldv->is_string()) {
                std::wstring old_id = sanitize_rule_id(oldv->as_string());
                if (!old_id.empty() && old_id != clean_id) {
                    fs::remove(fs::path(rules_dir_) / (old_id + L".json"), ec);
                }
            }

            json::Object out;
            out["id"] = wide_to_utf8(clean_id);
            out["file_path"] = wide_to_utf8(dest.wstring());
            return json_ok(req_id, json::Value(std::move(out)));
        }

        if (action == "deleteRule") {
            if (!payload || !payload->is_object()) return json_err(req_id, "Missing payload");
            const auto* idv = payload->get("id");
            if (!idv || !idv->is_string()) return json_err(req_id, "Missing rule id");
            std::wstring clean_id = sanitize_rule_id(idv->as_string());
            if (clean_id.empty()) return json_err(req_id, "Invalid rule id");
            std::error_code ec;
            fs::remove(fs::path(rules_dir_) / (clean_id + L".json"), ec);
            return json_ok(req_id, json::Value(true));
        }

        if (action == "applyIfeo") {
            int rc = run_bridle_elevated(L"apply");
            if (rc == -2) return json_err(req_id, "已取消管理员授权");
            if (rc != 0) return json_err(req_id, "同步 IFEO 失败（退出码 " + std::to_string(rc) + "）");
            return json_ok(req_id, json::Value(true));
        }

        if (action == "resetIfeo") {
            int rc = run_bridle_elevated(L"reset");
            if (rc == -2) return json_err(req_id, "已取消管理员授权");
            if (rc != 0) return json_err(req_id, "撤销 IFEO 失败（退出码 " + std::to_string(rc) + "）");
            return json_ok(req_id, json::Value(true));
        }

        if (action == "explain") {
            if (!payload || !payload->is_object()) return json_err(req_id, "Missing payload");
            const auto* exev = payload->get("exe");
            if (!exev || !exev->is_string() || exev->as_string().empty()) {
                return json_err(req_id, "请填写或选择目标程序路径");
            }
            std::wstring args = L"--json explain " + quote_arg(utf8_to_wide(exev->as_string()));
            if (const auto* v = payload->get("fs"); v && v->is_string() && !v->as_string().empty()) {
                args += L" --fs " + quote_arg(utf8_to_wide(v->as_string()));
            }
            if (const auto* v = payload->get("proc"); v && v->is_string() && !v->as_string().empty()) {
                args += L" --proc " + quote_arg(utf8_to_wide(v->as_string()));
            }
            if (const auto* v = payload->get("reg"); v && v->is_string() && !v->as_string().empty()) {
                args += L" --reg " + quote_arg(utf8_to_wide(v->as_string()));
            }
            auto r = run_bridle(args);
            if (r.stdout_utf8.empty()) return json_err(req_id, "explain 执行失败");
            return json_ok(req_id, json::parse(r.stdout_utf8));
        }

        if (action == "clearStats") {
            std::wstring args = L"--json stats --clear";
            if (payload && payload->is_object()) {
                if (const auto* rv = payload->get("rule"); rv && rv->is_string() && !rv->as_string().empty()) {
                    args += L" " + quote_arg(utf8_to_wide(rv->as_string()));
                }
            }
            run_bridle(args);
            return json_ok(req_id, json::Value(true));
        }

        if (action == "pickFolder") {
            std::wstring p = pick_folder();
            return json_ok(req_id, json::Value(wide_to_utf8(p)));
        }

        if (action == "pickExe") {
            std::wstring p = pick_executable();
            return json_ok(req_id, json::Value(wide_to_utf8(p)));
        }

        if (action == "openRulesDir") {
            std::error_code ec;
            fs::create_directories(fs::path(rules_dir_), ec);
            ShellExecuteW(hwnd_, L"open", rules_dir_.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return json_ok(req_id, json::Value(true));
        }

        return json_err(req_id, "Unknown action: " + action);
    } catch (const std::exception& e) {
        return json_err(req_id, e.what());
    }
}

} // namespace bridle::ui
