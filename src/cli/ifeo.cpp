#include "cli/ifeo.hpp"
#include "common/path_util.hpp"

#include <windows.h>
#include <filesystem>
#include <set>
#include <unordered_map>

namespace bridle::ifeo {

namespace {

constexpr const wchar_t* kIfeoRoot = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Image File Execution Options";

std::wstring format_win32_error(DWORD err) {
    if (err == ERROR_ACCESS_DENIED) {
        return L"Access denied (run in an elevated Administrator terminal to update IFEO)";
    }
    wchar_t* buf = nullptr;
    DWORD n = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, err, 0, reinterpret_cast<LPWSTR>(&buf), 0, nullptr);
    std::wstring msg = (n > 0 && buf) ? std::wstring(buf, n) : (L"Win32 error " + std::to_wstring(err));
    if (buf) LocalFree(buf);
    while (!msg.empty() && (msg.back() == L'\r' || msg.back() == L'\n')) msg.pop_back();
    return msg;
}

std::wstring build_debugger_cmd(const std::wstring& bridle_exe_path) {
    return L"\"" + bridle_exe_path + L"\" --ifeo-launch";
}

bool is_ours(const std::wstring& val, const std::wstring& bridle_exe_path) {
    std::wstring low_val = to_lower_copy(val);
    if (low_val.find(L"--ifeo-launch") == std::wstring::npos) return false;
    std::wstring low_exe = to_lower_copy(bridle_exe_path);
    if (low_val.find(low_exe) != std::wstring::npos) return true;
    // Also recognize sibling bridle.exe / bridlew.exe in the same directory so upgrades & reset stay clean.
    std::filesystem::path dir = std::filesystem::path(bridle_exe_path).parent_path();
    std::wstring alt1 = to_lower_copy((dir / L"bridle.exe").wstring());
    std::wstring alt2 = to_lower_copy((dir / L"bridlew.exe").wstring());
    return low_val.find(alt1) != std::wstring::npos || low_val.find(alt2) != std::wstring::npos;
}

bool is_exact_debugger(const std::wstring& val, const std::wstring& bridle_exe_path) {
    return to_lower_copy(val) == to_lower_copy(build_debugger_cmd(bridle_exe_path));
}

bool query_existing_debugger(const std::wstring& exe_name, std::wstring& out_val) {
    out_val.clear();
    std::wstring subkey = std::wstring(kIfeoRoot) + L"\\" + exe_name;
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, subkey.c_str(), 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    wchar_t buf[1024]{};
    DWORD type = 0;
    DWORD cb = sizeof(buf);
    LONG rc = RegQueryValueExW(hKey, L"Debugger", nullptr, &type, reinterpret_cast<BYTE*>(buf), &cb);
    RegCloseKey(hKey);
    if (rc == ERROR_SUCCESS && type == REG_SZ) {
        out_val = buf;
        return !out_val.empty();
    }
    return false;
}

bool write_debugger(const std::wstring& exe_name, const std::wstring& bridle_exe_path, std::wstring& err_out) {
    std::wstring subkey = std::wstring(kIfeoRoot) + L"\\" + exe_name;
    HKEY hKey = nullptr;
    LONG rc = RegCreateKeyExW(HKEY_LOCAL_MACHINE, subkey.c_str(), 0, nullptr,
                              REG_OPTION_NON_VOLATILE, KEY_SET_VALUE | KEY_QUERY_VALUE, nullptr, &hKey, nullptr);
    if (rc != ERROR_SUCCESS) {
        err_out = format_win32_error(static_cast<DWORD>(rc));
        return false;
    }
    std::wstring cmd = build_debugger_cmd(bridle_exe_path);
    rc = RegSetValueExW(hKey, L"Debugger", 0, REG_SZ,
                        reinterpret_cast<const BYTE*>(cmd.c_str()),
                        static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);
    if (rc != ERROR_SUCCESS) {
        err_out = format_win32_error(static_cast<DWORD>(rc));
        return false;
    }
    return true;
}

bool delete_our_debugger(const std::wstring& exe_name, const std::wstring& bridle_exe_path, std::wstring& err_out) {
    std::wstring subkey = std::wstring(kIfeoRoot) + L"\\" + exe_name;
    HKEY hKey = nullptr;
    LONG rc = RegOpenKeyExW(HKEY_LOCAL_MACHINE, subkey.c_str(), 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &hKey);
    if (rc == ERROR_FILE_NOT_FOUND) return true;
    if (rc != ERROR_SUCCESS) {
        err_out = format_win32_error(static_cast<DWORD>(rc));
        return false;
    }
    wchar_t existing[1024]{};
    DWORD type = 0;
    DWORD cb = sizeof(existing);
    rc = RegQueryValueExW(hKey, L"Debugger", nullptr, &type, reinterpret_cast<BYTE*>(existing), &cb);
    if (rc != ERROR_SUCCESS || type != REG_SZ || !is_ours(existing, bridle_exe_path)) {
        RegCloseKey(hKey);
        return true;
    }
    rc = RegDeleteValueW(hKey, L"Debugger");
    DWORD val_count = 0, sub_count = 0;
    RegQueryInfoKeyW(hKey, nullptr, nullptr, nullptr, &sub_count, nullptr, nullptr, &val_count,
                     nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(hKey);
    if (rc != ERROR_SUCCESS) {
        err_out = format_win32_error(static_cast<DWORD>(rc));
        return false;
    }
    if (val_count == 0 && sub_count == 0) {
        RegDeleteKeyW(HKEY_LOCAL_MACHINE, subkey.c_str());
    }
    return true;
}

} // namespace

std::vector<std::pair<std::wstring, std::wstring>> list_managed(const std::wstring& bridle_exe_path) {
    std::vector<std::pair<std::wstring, std::wstring>> out;
    HKEY hRoot = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kIfeoRoot, 0, KEY_ENUMERATE_SUB_KEYS, &hRoot) != ERROR_SUCCESS) {
        return out;
    }
    for (DWORD i = 0;; ++i) {
        wchar_t name[256]{};
        DWORD name_len = static_cast<DWORD>(std::size(name));
        LONG rc = RegEnumKeyExW(hRoot, i, name, &name_len, nullptr, nullptr, nullptr, nullptr);
        if (rc == ERROR_NO_MORE_ITEMS) break;
        if (rc != ERROR_SUCCESS) continue;

        HKEY hSub = nullptr;
        if (RegOpenKeyExW(hRoot, name, 0, KEY_QUERY_VALUE, &hSub) == ERROR_SUCCESS) {
            wchar_t val[1024]{};
            DWORD type = 0;
            DWORD cb = sizeof(val);
            if (RegQueryValueExW(hSub, L"Debugger", nullptr, &type, reinterpret_cast<BYTE*>(val), &cb) == ERROR_SUCCESS &&
                type == REG_SZ && is_ours(val, bridle_exe_path)) {
                out.emplace_back(to_lower_copy(name), val);
            }
            RegCloseKey(hSub);
        }
    }
    RegCloseKey(hRoot);
    return out;
}

bool reconcile(
    const std::vector<std::wstring>& desired_exe_names,
    const std::wstring& bridle_exe_path,
    bool dry_run,
    ReconcilePlan& plan_out,
    std::wstring& err_out) {

    plan_out = ReconcilePlan{};
    std::set<std::wstring> desired;
    for (const auto& name : desired_exe_names) {
        if (!name.empty() && name.find_first_of(L"\\/") == std::wstring::npos) {
            desired.insert(to_lower_copy(name));
        }
    }

    auto managed = list_managed(bridle_exe_path);
    std::unordered_map<std::wstring, std::wstring> current;
    for (const auto& [name, val] : managed) {
        current[name] = val;
    }

    for (const auto& name : desired) {
        auto it = current.find(name);
        if (it != current.end()) {
            if (is_exact_debugger(it->second, bridle_exe_path)) {
                plan_out.unchanged.push_back(name);
            } else {
                // Upgrade existing bridle.exe IFEO entry cleanly to bridlew.exe
                plan_out.to_add.push_back(name);
            }
            continue;
        }
        std::wstring existing;
        if (query_existing_debugger(name, existing) && !is_ours(existing, bridle_exe_path)) {
            plan_out.conflicts.push_back(name + L" (owned by: " + existing + L")");
            continue;
        }
        plan_out.to_add.push_back(name);
    }

    for (const auto& [name, _] : current) {
        if (!desired.count(name)) {
            plan_out.to_remove.push_back(name);
        }
    }

    if (dry_run) return true;

    for (const auto& name : plan_out.to_add) {
        if (!write_debugger(name, bridle_exe_path, err_out)) {
            return false;
        }
    }
    for (const auto& name : plan_out.to_remove) {
        if (!delete_our_debugger(name, bridle_exe_path, err_out)) {
            return false;
        }
    }
    return true;
}

bool reset_all(
    const std::wstring& bridle_exe_path,
    std::vector<std::wstring>& removed_out,
    std::wstring& err_out) {
    removed_out.clear();
    auto managed = list_managed(bridle_exe_path);
    for (const auto& [name, _] : managed) {
        if (!delete_our_debugger(name, bridle_exe_path, err_out)) {
            return false;
        }
        removed_out.push_back(name);
    }
    return true;
}

} // namespace bridle::ifeo
