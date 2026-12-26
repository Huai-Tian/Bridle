#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <winhttp.h>
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace {

std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring to_lower(std::wstring s) {
    for (auto& c : s) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return s;
}

std::wstring to_upper(std::wstring s) {
    for (auto& c : s) {
        if (c >= L'a' && c <= L'z') c = static_cast<wchar_t>(c - L'a' + L'A');
    }
    return s;
}

std::wstring to_forward_slashes(std::wstring s) {
    for (auto& c : s) {
        if (c == L'\\') c = L'/';
    }
    return s;
}

bool dir_sees_name(const std::wstring& dir, const std::wstring& target_name) {
    WIN32_FIND_DATAW fd{};
    std::wstring pat = dir + L"\\*";
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    std::wstring wanted = to_lower(target_name);
    do {
        if (to_lower(fd.cFileName) == wanted) {
            found = true;
            break;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

bool find_direct_sees(const std::wstring& path) {
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(path.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    FindClose(h);
    return true;
}

bool can_open_file(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

bool attr_exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool attrex_exists(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    return GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) != FALSE;
}

bool proc_toolhelp_sees(const std::wstring& proc_name) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    bool found = false;
    std::wstring wanted = to_lower(proc_name);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (to_lower(pe.szExeFile) == wanted) {
                found = true;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

bool proc_psapi_sees_pid(DWORD target_pid) {
    if (target_pid == 0) return false;
    std::vector<DWORD> pids(4096);
    DWORD needed = 0;
    if (!EnumProcesses(pids.data(), static_cast<DWORD>(pids.size() * sizeof(DWORD)), &needed)) {
        return false;
    }
    size_t count = needed / sizeof(DWORD);
    for (size_t i = 0; i < count; ++i) {
        if (pids[i] == target_pid) return true;
    }
    return false;
}

bool reg_enum_sees(const std::wstring& parent_subkey, const std::wstring& child_name) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, parent_subkey.c_str(), 0, KEY_ENUMERATE_SUB_KEYS, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    bool found = false;
    std::wstring wanted = to_lower(child_name);
    for (DWORD i = 0;; ++i) {
        wchar_t name[256]{};
        DWORD len = static_cast<DWORD>(std::size(name));
        LONG rc = RegEnumKeyExW(hKey, i, name, &len, nullptr, nullptr, nullptr, nullptr);
        if (rc == ERROR_NO_MORE_ITEMS) break;
        if (rc == ERROR_SUCCESS && to_lower(name) == wanted) {
            found = true;
            break;
        }
    }
    RegCloseKey(hKey);
    return found;
}

bool reg_open_ok(const std::wstring& subkey) {
    HKEY hKey = nullptr;
    LONG rc = RegOpenKeyExW(HKEY_CURRENT_USER, subkey.c_str(), 0, KEY_READ, &hKey);
    if (rc == ERROR_SUCCESS) {
        RegCloseKey(hKey);
        return true;
    }
    return false;
}

bool reg_create_probe_ok(const std::wstring& subkey) {
    HKEY hKey = nullptr;
    DWORD disp = 0;
    LONG rc = RegCreateKeyExW(HKEY_CURRENT_USER, subkey.c_str(), 0, nullptr, 0,
                              KEY_READ, nullptr, &hKey, &disp);
    if (rc == ERROR_SUCCESS) {
        RegCloseKey(hKey);
        return true;
    }
    return false;
}

bool net_tcp_table_sees_port(uint16_t port) {
    DWORD sz = 0;
    GetExtendedTcpTable(nullptr, &sz, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0);
    if (sz == 0) return false;
    std::vector<uint8_t> buf(sz + 4096);
    sz = static_cast<DWORD>(buf.size());
    if (GetExtendedTcpTable(buf.data(), &sz, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0) != NO_ERROR) {
        return false;
    }
    const auto* tbl = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID*>(buf.data());
    for (DWORD i = 0; i < tbl->dwNumEntries; ++i) {
        uint16_t lp = ntohs(static_cast<uint16_t>(tbl->table[i].dwLocalPort & 0xFFFFu));
        if (lp == port) return true;
    }
    return false;
}

bool net_connect_loopback_port(uint16_t port) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return false;
    sockaddr_in sin{};
    sin.sin_family = AF_INET;
    sin.sin_addr.S_un.S_addr = htonl(INADDR_LOOPBACK);
    sin.sin_port = htons(port);
    int rc = connect(s, reinterpret_cast<const sockaddr*>(&sin), sizeof(sin));
    closesocket(s);
    return rc == 0;
}

bool net_all_macs_masked() {
    ULONG sz = 32768;
    std::vector<uint8_t> buf(sz);
    ULONG rc = GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()), &sz);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        buf.resize(sz);
        rc = GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()), &sz);
    }
    if (rc != ERROR_SUCCESS) return false;
    static constexpr BYTE kDummy[6] = {0x02, 0x00, 0x00, 0x00, 0x00, 0x01};
    bool saw_any = false;
    for (auto* a = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()); a; a = a->Next) {
        if (a->PhysicalAddressLength == 6) {
            saw_any = true;
            if (std::memcmp(a->PhysicalAddress, kDummy, 6) != 0) return false;
        }
    }
    return saw_any;
}

DWORD net_arp_entry_count() {
    ULONG sz = 0;
    GetIpNetTable(nullptr, &sz, FALSE);
    if (sz == 0) return 0;
    std::vector<uint8_t> buf(sz + 1024);
    sz = static_cast<ULONG>(buf.size());
    if (GetIpNetTable(reinterpret_cast<PMIB_IPNETTABLE>(buf.data()), &sz, FALSE) != NO_ERROR) {
        return 0;
    }
    return reinterpret_cast<const MIB_IPNETTABLE*>(buf.data())->dwNumEntries;
}

bool net_lan_connect_blocked() {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return false;
    sockaddr_in sin{};
    sin.sin_family = AF_INET;
    inet_pton(AF_INET, "192.168.254.254", &sin.sin_addr);
    sin.sin_port = htons(80);
    int rc = connect(s, reinterpret_cast<const sockaddr*>(&sin), sizeof(sin));
    int err = WSAGetLastError();
    closesocket(s);
    return rc == SOCKET_ERROR && err == WSAEHOSTUNREACH;
}

bool net_icmp_lan_blocked() {
    HANDLE hIcmp = IcmpCreateFile();
    if (hIcmp == INVALID_HANDLE_VALUE) return false;
    IPAddr dest = 0;
    inet_pton(AF_INET, "192.168.254.254", &dest);
    char send_data[8] = "bridle";
    uint8_t reply_buf[sizeof(ICMP_ECHO_REPLY) + 32]{};
    SetLastError(0);
    DWORD rc = IcmpSendEcho(hIcmp, dest, send_data, sizeof(send_data), nullptr,
                            reply_buf, sizeof(reply_buf), 30);
    DWORD err = GetLastError();
    IcmpCloseHandle(hIcmp);
    return rc == 0 && err == IP_DEST_HOST_UNREACHABLE;
}

bool net_proxy_env_visible() {
    wchar_t buf[256]{};
    return GetEnvironmentVariableW(L"HTTP_PROXY", buf, static_cast<DWORD>(std::size(buf))) > 0;
}

bool net_late_winhttp_proxy_hidden() {
    HMODULE hWh = LoadLibraryW(L"winhttp.dll");
    if (!hWh) return false;
    using FnDefProxy = BOOL(WINAPI*)(WINHTTP_PROXY_INFO*);
    auto fn = reinterpret_cast<FnDefProxy>(GetProcAddress(hWh, "WinHttpGetDefaultProxyConfiguration"));
    if (!fn) {
        FreeLibrary(hWh);
        return false;
    }
    WINHTTP_PROXY_INFO info{};
    info.dwAccessType = WINHTTP_ACCESS_TYPE_NAMED_PROXY;
    BOOL ok = fn(&info);
    bool hidden = ok && info.dwAccessType == WINHTTP_ACCESS_TYPE_NO_PROXY && info.lpszProxy == nullptr;
    if (info.lpszProxy) GlobalFree(info.lpszProxy);
    if (info.lpszProxyBypass) GlobalFree(info.lpszProxyBypass);
    FreeLibrary(hWh);
    return hidden;
}

std::wstring build_child_args(
    const std::wstring& tag,
    const std::wstring& dir,
    const std::wstring& hidden_name,
    const std::wstring& regex_file,
    const std::wstring& visible_name,
    const std::wstring& allow_file,
    const std::wstring& proc_name,
    DWORD proc_pid,
    const std::wstring& reg_parent,
    const std::wstring& reg_hidden,
    const std::wstring& reg_regex,
    const std::wstring& reg_visible,
    uint16_t net_port,
    bool net_check,
    const std::wstring& next_spawn,
    const std::wstring& next_tag) {
    std::wstring cmd = L" --tag \"" + tag + L"\"";
    if (!dir.empty()) cmd += L" --dir \"" + dir + L"\"";
    if (!hidden_name.empty()) cmd += L" --hidden-name \"" + hidden_name + L"\"";
    if (!regex_file.empty()) cmd += L" --regex-file \"" + regex_file + L"\"";
    if (!visible_name.empty()) cmd += L" --visible-name \"" + visible_name + L"\"";
    if (!allow_file.empty()) cmd += L" --allow-file \"" + allow_file + L"\"";
    if (!proc_name.empty()) cmd += L" --proc \"" + proc_name + L"\"";
    if (proc_pid != 0) cmd += L" --proc-pid " + std::to_wstring(proc_pid);
    if (!reg_parent.empty()) cmd += L" --reg-parent \"" + reg_parent + L"\"";
    if (!reg_hidden.empty()) cmd += L" --reg-hidden \"" + reg_hidden + L"\"";
    if (!reg_regex.empty()) cmd += L" --reg-regex \"" + reg_regex + L"\"";
    if (!reg_visible.empty()) cmd += L" --reg-visible \"" + reg_visible + L"\"";
    if (net_port != 0) cmd += L" --net-port " + std::to_wstring(net_port);
    if (net_check) cmd += L" --net-check";
    if (!next_spawn.empty()) {
        cmd += L" --spawn \"" + next_spawn + L"\" --spawn-tag \"" + next_tag + L"\"";
    }
    return cmd;
}

} // namespace

int wmain(int argc, wchar_t* argv[]) {
    std::wstring tag = L"ROOT";
    std::wstring dir;
    std::wstring hidden_name;
    std::wstring regex_file;
    std::wstring visible_name;
    std::wstring allow_file;
    std::wstring proc_name;
    DWORD proc_pid = 0;
    std::wstring reg_parent;
    std::wstring reg_hidden;
    std::wstring reg_regex;
    std::wstring reg_visible;
    uint16_t net_port = 0;
    bool net_check = false;
    std::wstring spawn_exe;
    std::wstring spawn_tag = L"CHILD";
    std::wstring hop2_exe;
    std::wstring hop2_tag = L"HOP2";
    bool spawn_detached = false;
    DWORD spoof_ppid = 0;
    std::wstring out_file;

    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--tag" && i + 1 < argc) tag = argv[++i];
        else if (a == L"--dir" && i + 1 < argc) dir = argv[++i];
        else if (a == L"--hidden-name" && i + 1 < argc) hidden_name = argv[++i];
        else if (a == L"--regex-file" && i + 1 < argc) regex_file = argv[++i];
        else if (a == L"--visible-name" && i + 1 < argc) visible_name = argv[++i];
        else if (a == L"--allow-file" && i + 1 < argc) allow_file = argv[++i];
        else if (a == L"--proc" && i + 1 < argc) proc_name = argv[++i];
        else if (a == L"--proc-pid" && i + 1 < argc) proc_pid = static_cast<DWORD>(_wtoi(argv[++i]));
        else if (a == L"--reg-parent" && i + 1 < argc) reg_parent = argv[++i];
        else if (a == L"--reg-hidden" && i + 1 < argc) reg_hidden = argv[++i];
        else if (a == L"--reg-regex" && i + 1 < argc) reg_regex = argv[++i];
        else if (a == L"--reg-visible" && i + 1 < argc) reg_visible = argv[++i];
        else if (a == L"--net-port" && i + 1 < argc) net_port = static_cast<uint16_t>(_wtoi(argv[++i]));
        else if (a == L"--net-check") net_check = true;
        else if (a == L"--spawn" && i + 1 < argc) spawn_exe = argv[++i];
        else if (a == L"--spawn-tag" && i + 1 < argc) spawn_tag = argv[++i];
        else if (a == L"--hop2" && i + 1 < argc) hop2_exe = argv[++i];
        else if (a == L"--hop2-tag" && i + 1 < argc) hop2_tag = argv[++i];
        else if (a == L"--detached") spawn_detached = true;
        else if (a == L"--spoof-ppid" && i + 1 < argc) spoof_ppid = static_cast<DWORD>(_wtoi(argv[++i]));
        else if (a == L"--out-file" && i + 1 < argc) out_file = argv[++i];
    }

#if defined(_M_AMD64)
    const char* arch = "x64";
#else
    const char* arch = "x86";
#endif

    std::string pfx = "[" + wide_to_utf8(tag) + ":" + arch + "] ";
    std::string report;
    auto emit = [&](const std::string& line) {
        report += pfx + line + "\n";
    };

    emit(std::string("DEBUGGER:") + (IsDebuggerPresent() ? "YES" : "NO"));

    if (!dir.empty() && !hidden_name.empty()) {
        std::wstring hidden_dir = dir + L"\\" + hidden_name;
        std::wstring hidden_file = hidden_dir + L"\\secret.txt";
        std::wstring ext_hidden = L"\\\\?\\" + to_upper(hidden_file);
        std::wstring slash_hidden = to_forward_slashes(hidden_file);

        emit(std::string("DIR_SEES_HIDDEN:") + (dir_sees_name(dir, hidden_name) ? "YES" : "NO"));
        emit(std::string("FIND_DIRECT_HIDDEN:") + (find_direct_sees(hidden_dir) ? "YES" : "NO"));
        emit(std::string("OPEN_HIDDEN:") + (can_open_file(hidden_file) ? "YES" : "NO"));
        emit(std::string("ATTR_HIDDEN_DIR:") + (attr_exists(hidden_dir) ? "YES" : "NO"));
        emit(std::string("ATTR_HIDDEN_FILE:") + (attr_exists(hidden_file) ? "YES" : "NO"));
        emit(std::string("ATTREX_HIDDEN:") + (attrex_exists(hidden_file) ? "YES" : "NO"));
        emit(std::string("EXTPATH_HIDDEN:") + ((can_open_file(ext_hidden) || attr_exists(ext_hidden)) ? "YES" : "NO"));
        emit(std::string("SLASH_HIDDEN:") + ((can_open_file(slash_hidden) || attr_exists(slash_hidden)) ? "YES" : "NO"));
    }
    if (!dir.empty() && !regex_file.empty()) {
        std::wstring re_full = dir + L"\\" + regex_file;
        emit(std::string("DIR_SEES_REGEX:") + (dir_sees_name(dir, regex_file) ? "YES" : "NO"));
        emit(std::string("OPEN_REGEX:") + (can_open_file(re_full) ? "YES" : "NO"));
        emit(std::string("ATTR_REGEX:") + (attr_exists(re_full) ? "YES" : "NO"));
    }
    if (!dir.empty() && !visible_name.empty()) {
        std::wstring vis_dir = dir + L"\\" + visible_name;
        emit(std::string("DIR_SEES_VISIBLE:") + (dir_sees_name(dir, visible_name) ? "YES" : "NO"));
        emit(std::string("ATTR_VISIBLE:") + (attr_exists(vis_dir) ? "YES" : "NO"));
    }
    if (!allow_file.empty()) {
        emit(std::string("OPEN_ALLOWED:") + (can_open_file(allow_file) ? "YES" : "NO"));
        emit(std::string("ATTR_ALLOWED:") + (attr_exists(allow_file) ? "YES" : "NO"));
    }
    if (!proc_name.empty()) {
        emit(std::string("PROC_TOOLHELP:") + (proc_toolhelp_sees(proc_name) ? "YES" : "NO"));
    }
    if (proc_pid != 0) {
        emit(std::string("PROC_PSAPI:") + (proc_psapi_sees_pid(proc_pid) ? "YES" : "NO"));
    }
    if (!reg_parent.empty() && !reg_hidden.empty()) {
        std::wstring full_key = reg_parent + L"\\" + reg_hidden;
        emit(std::string("REG_ENUM_HIDDEN:") + (reg_enum_sees(reg_parent, reg_hidden) ? "YES" : "NO"));
        emit(std::string("REG_OPEN_HIDDEN:") + (reg_open_ok(full_key) ? "YES" : "NO"));
        emit(std::string("REG_CREATE_HIDDEN:") + (reg_create_probe_ok(full_key) ? "YES" : "NO"));
    }
    if (!reg_parent.empty() && !reg_regex.empty()) {
        emit(std::string("REG_ENUM_REGEX:") + (reg_enum_sees(reg_parent, reg_regex) ? "YES" : "NO"));
        emit(std::string("REG_OPEN_REGEX:") + (reg_open_ok(reg_parent + L"\\" + reg_regex) ? "YES" : "NO"));
    }
    if (!reg_parent.empty() && !reg_visible.empty()) {
        emit(std::string("REG_ENUM_VISIBLE:") + (reg_enum_sees(reg_parent, reg_visible) ? "YES" : "NO"));
    }

    if (net_port != 0 || net_check) {
        WSADATA wsa{};
        WSAStartup(MAKEWORD(2, 2), &wsa);
        if (net_port != 0) {
            emit(std::string("NET_TCP_SEES_PORT:") + (net_tcp_table_sees_port(net_port) ? "YES" : "NO"));
            emit(std::string("NET_CONNECT_PORT:") + (net_connect_loopback_port(net_port) ? "YES" : "NO"));
        }
        if (net_check) {
            emit(std::string("NET_MAC_MASKED:") + (net_all_macs_masked() ? "YES" : "NO"));
            emit(std::string("NET_ARP_COUNT:") + std::to_string(net_arp_entry_count()));
            emit(std::string("NET_LAN_BLOCKED:") + (net_lan_connect_blocked() ? "YES" : "NO"));
            emit(std::string("NET_ICMP_BLOCKED:") + (net_icmp_lan_blocked() ? "YES" : "NO"));
            emit(std::string("NET_PROXY_ENV:") + (net_proxy_env_visible() ? "YES" : "NO"));
            emit(std::string("NET_WINHTTP_PROXY_HIDDEN:") + (net_late_winhttp_proxy_hidden() ? "YES" : "NO"));
        }
        WSACleanup();
    }

    if (!out_file.empty()) {
        HANDLE hOut = CreateFileW(out_file.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                  nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hOut != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(hOut, report.data(), static_cast<DWORD>(report.size()), &written, nullptr);
            CloseHandle(hOut);
        }
    }
    std::cout << report;
    std::cout.flush();

    if (!spawn_exe.empty()) {
        std::wstring cmd = L"\"" + spawn_exe + L"\"" + build_child_args(
            spawn_tag, dir, hidden_name, regex_file, visible_name, allow_file,
            proc_name, proc_pid, reg_parent, reg_hidden, reg_regex, reg_visible,
            net_port, net_check, hop2_exe, hop2_tag);

        // When spoofing parent PID, inherited handles belong to the spoofed parent so use an output file.
        std::wstring child_out_file;
        if (spoof_ppid != 0) {
            wchar_t tmp_dir[MAX_PATH]{};
            GetTempPathW(static_cast<DWORD>(std::size(tmp_dir)), tmp_dir);
            child_out_file = std::wstring(tmp_dir) + L"bridle_spoof_" +
                             std::to_wstring(GetCurrentProcessId()) + L"_" +
                             std::to_wstring(GetTickCount()) + L".txt";
            cmd += L" --out-file \"" + child_out_file + L"\"";
        }

        std::vector<wchar_t> cmd_mut(cmd.begin(), cmd.end());
        cmd_mut.push_back(L'\0');

        PROCESS_INFORMATION pi{};
        BOOL created = FALSE;

        if (spoof_ppid != 0) {
            HANDLE hParent = OpenProcess(PROCESS_CREATE_PROCESS, FALSE, spoof_ppid);
            if (!hParent) {
                std::cout << pfx << "SPOOF_OPEN_FAILED:" << GetLastError() << "\n";
                return 0;
            }
            SIZE_T attr_size = 0;
            InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
            std::vector<uint8_t> attr_buf(attr_size);
            auto* attr_list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr_buf.data());
            InitializeProcThreadAttributeList(attr_list, 1, 0, &attr_size);
            UpdateProcThreadAttribute(attr_list, 0, PROC_THREAD_ATTRIBUTE_PARENT_PROCESS,
                                      &hParent, sizeof(hParent), nullptr, nullptr);

            STARTUPINFOEXW siex{};
            siex.StartupInfo.cb = sizeof(siex);
            siex.lpAttributeList = attr_list;
            DWORD flags = EXTENDED_STARTUPINFO_PRESENT | DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP;
            created = CreateProcessW(spawn_exe.c_str(), cmd_mut.data(), nullptr, nullptr,
                                     FALSE, flags, nullptr, nullptr, &siex.StartupInfo, &pi);
            DeleteProcThreadAttributeList(attr_list);
            CloseHandle(hParent);
        } else {
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            DWORD flags = spawn_detached ? (DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP) : 0;

            HANDLE hRead = nullptr, hWrite = nullptr;
            if (spawn_detached) {
                SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
                CreatePipe(&hRead, &hWrite, &sa, 0);
                SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);
                si.dwFlags = STARTF_USESTDHANDLES;
                si.hStdOutput = hWrite;
                si.hStdError = hWrite;
            }

            created = CreateProcessW(spawn_exe.c_str(), cmd_mut.data(), nullptr, nullptr,
                                     TRUE, flags, nullptr, nullptr, &si, &pi);
            if (hWrite) CloseHandle(hWrite);
            if (created && hRead) {
                char buf[4096];
                DWORD rd = 0;
                while (ReadFile(hRead, buf, sizeof(buf) - 1, &rd, nullptr) && rd > 0) {
                    buf[rd] = '\0';
                    std::cout << buf;
                }
            }
            if (hRead) CloseHandle(hRead);
        }

        if (created) {
            WaitForSingleObject(pi.hProcess, 15000);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);

            if (!child_out_file.empty()) {
                HANDLE hIn = CreateFileW(child_out_file.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                         nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (hIn != INVALID_HANDLE_VALUE) {
                    char buf[4096];
                    DWORD rd = 0;
                    while (ReadFile(hIn, buf, sizeof(buf) - 1, &rd, nullptr) && rd > 0) {
                        buf[rd] = '\0';
                        std::cout << buf;
                    }
                    CloseHandle(hIn);
                }
                DeleteFileW(child_out_file.c_str());
            }
        } else {
            std::cout << pfx << "SPAWN_FAILED:" << GetLastError() << "\n";
        }
    }

    std::cout.flush();
    return 0;
}
