#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <winhttp.h>
#include <detours.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

#include "common/path_util.hpp"
#include "hook/guard.hpp"
#include "hook/hook_state.hpp"

namespace bridle::hook {

namespace {

// NT Loader DLL notification structures (documented on Vista+)
struct LDR_DLL_LOADED_NOTIFICATION_DATA_T {
    ULONG Flags;
    PCUNICODE_STRING FullDllName;
    PCUNICODE_STRING BaseDllName;
    PVOID DllBase;
    ULONG SizeOfImage;
};

struct LDR_DLL_UNLOADED_NOTIFICATION_DATA_T {
    ULONG Flags;
    PCUNICODE_STRING FullDllName;
    PCUNICODE_STRING BaseDllName;
    PVOID DllBase;
    ULONG SizeOfImage;
};

union LDR_DLL_NOTIFICATION_DATA_T {
    LDR_DLL_LOADED_NOTIFICATION_DATA_T Loaded;
    LDR_DLL_UNLOADED_NOTIFICATION_DATA_T Unloaded;
};

constexpr ULONG kLdrDllNotificationReasonLoaded = 1;

using FnLdrDllNotification = VOID(CALLBACK*)(ULONG NotificationReason,
                                             const LDR_DLL_NOTIFICATION_DATA_T* NotificationData,
                                             PVOID Context);
using FnLdrRegisterDllNotification = NTSTATUS(NTAPI*)(ULONG Flags, FnLdrDllNotification NotificationFunction,
                                                      PVOID Context, PVOID* Cookie);
using FnLdrUnregisterDllNotification = NTSTATUS(NTAPI*)(PVOID Cookie);

// Dynamically resolved network API function pointer types (zero static import of ws2_32/iphlpapi/winhttp)
using FnGetAdaptersAddresses = ULONG(WINAPI*)(ULONG, ULONG, PVOID, PIP_ADAPTER_ADDRESSES, PULONG);
using FnGetAdaptersInfo = ULONG(WINAPI*)(PIP_ADAPTER_INFO, PULONG);
using FnGetIpNetTable = ULONG(WINAPI*)(PMIB_IPNETTABLE, PULONG, BOOL);
using FnGetIpNetTable2 = NTSTATUS(NETIOAPI_API_*)(ADDRESS_FAMILY, PMIB_IPNET_TABLE2*);
using FnGetExtendedTcpTable = DWORD(WINAPI*)(PVOID, PDWORD, BOOL, ULONG, TCP_TABLE_CLASS, ULONG);
using FnGetExtendedUdpTable = DWORD(WINAPI*)(PVOID, PDWORD, BOOL, ULONG, UDP_TABLE_CLASS, ULONG);
using FnIcmpSendEcho = DWORD(WINAPI*)(HANDLE, IPAddr, LPVOID, WORD, PIP_OPTION_INFORMATION, LPVOID, DWORD, DWORD);
using FnIcmpSendEcho2 = DWORD(WINAPI*)(HANDLE, HANDLE, PIO_APC_ROUTINE, PVOID, IPAddr, LPVOID, WORD,
                                       PIP_OPTION_INFORMATION, LPVOID, DWORD, DWORD);

using FnConnect = int(WSAAPI*)(SOCKET, const struct sockaddr*, int);
using FnWSAConnect = int(WSAAPI*)(SOCKET, const struct sockaddr*, int, LPWSABUF, LPWSABUF, LPQOS, LPQOS);
using FnWSAIoctl = int(WSAAPI*)(SOCKET, DWORD, LPVOID, DWORD, LPVOID, DWORD, LPDWORD, LPWSAOVERLAPPED,
                                LPWSAOVERLAPPED_COMPLETION_ROUTINE);
using FnWSASetLastError = void(WSAAPI*)(int);
using FnGetHostNameA = int(WSAAPI*)(char*, int);
using FnGetHostNameW = int(WSAAPI*)(PWSTR, int);

using FnWinHttpGetIEProxy = BOOL(WINAPI*)(WINHTTP_CURRENT_USER_IE_PROXY_CONFIG*);
using FnWinHttpGetDefaultProxy = BOOL(WINAPI*)(WINHTTP_PROXY_INFO*);

using FnGetEnvVarW = DWORD(WINAPI*)(LPCWSTR, LPWSTR, DWORD);
using FnGetEnvVarA = DWORD(WINAPI*)(LPCSTR, LPSTR, DWORD);

struct NetHookState {
    std::mutex mu;
    PVOID ldr_cookie{nullptr};
    bool iphlpapi_hooked{false};
    bool ws2_hooked{false};
    bool winhttp_hooked{false};
    bool env_hooked{false};

    FnGetAdaptersAddresses orig_get_adapters_addresses{nullptr};
    FnGetAdaptersInfo orig_get_adapters_info{nullptr};
    FnGetIpNetTable orig_get_ip_net_table{nullptr};
    FnGetIpNetTable2 orig_get_ip_net_table2{nullptr};
    FnGetExtendedTcpTable orig_get_ext_tcp_table{nullptr};
    FnGetExtendedUdpTable orig_get_ext_udp_table{nullptr};
    FnIcmpSendEcho orig_icmp_send_echo{nullptr};
    FnIcmpSendEcho2 orig_icmp_send_echo2{nullptr};

    FnConnect orig_connect{nullptr};
    FnWSAConnect orig_wsa_connect{nullptr};
    FnWSAIoctl orig_wsa_ioctl{nullptr};
    FnWSASetLastError fn_wsa_set_last_error{nullptr};
    FnGetHostNameA orig_gethostname_a{nullptr};
    FnGetHostNameW orig_gethostname_w{nullptr};
    LPFN_CONNECTEX orig_connect_ex{nullptr};

    FnWinHttpGetIEProxy orig_winhttp_ie_proxy{nullptr};
    FnWinHttpGetDefaultProxy orig_winhttp_def_proxy{nullptr};

    FnGetEnvVarW orig_get_env_w{nullptr};
    FnGetEnvVarA orig_get_env_a{nullptr};

    // Cached local gateway & DNS addresses exempt from hide_lan (retried until iphlpapi is loaded)
    std::mutex lan_allow_mu;
    bool lan_exempt_loaded{false};
    std::unordered_set<uint32_t> lan_exempt_ipv4;
    std::vector<std::array<uint8_t, 16>> lan_exempt_ipv6;
};

NetHookState& net_state() {
    static NetHookState s;
    return s;
}

inline uint16_t swap16(uint16_t v) {
    return static_cast<uint16_t>((v >> 8) | (v << 8));
}

inline uint32_t swap32(uint32_t v) {
    return ((v & 0x000000FFu) << 24) | ((v & 0x0000FF00u) << 8) |
           ((v & 0x00FF0000u) >> 8) | ((v & 0xFF000000u) >> 24);
}

bool is_ipv4_loopback(uint32_t host_ip) {
    return (host_ip & 0xFF000000u) == 0x7F000000u; // 127.0.0.0/8
}

bool is_ipv4_private_lan(uint32_t host_ip) {
    if ((host_ip & 0xFF000000u) == 0x0A000000u) return true; // 10.0.0.0/8
    if ((host_ip & 0xFFF00000u) == 0xAC100000u) return true; // 172.16.0.0/12
    if ((host_ip & 0xFFFF0000u) == 0xC0A80000u) return true; // 192.168.0.0/16
    if ((host_ip & 0xFFFF0000u) == 0xA9FE0000u) return true; // 169.254.0.0/16
    return false;
}

std::wstring format_ipv4_host(uint32_t host_ip) {
    return std::to_wstring((host_ip >> 24) & 0xFFu) + L"." +
           std::to_wstring((host_ip >> 16) & 0xFFu) + L"." +
           std::to_wstring((host_ip >> 8) & 0xFFu) + L"." +
           std::to_wstring(host_ip & 0xFFu);
}

bool is_lan_exempt_ipv4(uint32_t host_ip) {
    auto& ns = net_state();
    std::lock_guard<std::mutex> lk(ns.lan_allow_mu);
    return ns.lan_exempt_ipv4.count(host_ip) != 0;
}

bool is_lan_exempt_ipv6(const in6_addr& addr) {
    auto& ns = net_state();
    std::lock_guard<std::mutex> lk(ns.lan_allow_mu);
    for (const auto& ex : ns.lan_exempt_ipv6) {
        if (std::memcmp(ex.data(), addr.u.Byte, 16) == 0) return true;
    }
    return false;
}

void ensure_lan_exempt_ips_cached() {
    auto& ns = net_state();
    std::lock_guard<std::mutex> lk(ns.lan_allow_mu);
    if (ns.lan_exempt_loaded) return;

    FnGetAdaptersAddresses fn = ns.orig_get_adapters_addresses;
    if (!fn) {
        HMODULE hIp = GetModuleHandleW(L"iphlpapi.dll");
        if (hIp) fn = reinterpret_cast<FnGetAdaptersAddresses>(GetProcAddress(hIp, "GetAdaptersAddresses"));
    }
    if (!fn) return; // iphlpapi not loaded yet; retry on subsequent calls instead of freezing empty

    ULONG sz = 32768;
    std::vector<uint8_t> buf(sz);
    ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST;
    ULONG rc = fn(AF_UNSPEC, flags, nullptr, reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()), &sz);
    if (rc == ERROR_BUFFER_OVERFLOW && sz <= 512 * 1024) {
        buf.resize(sz);
        rc = fn(AF_UNSPEC, flags, nullptr, reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()), &sz);
    }
    if (rc != ERROR_SUCCESS) return;

    auto record_sockaddr = [&](const sockaddr* sa) {
        if (!sa) return;
        if (sa->sa_family == AF_INET) {
            auto* sin = reinterpret_cast<const sockaddr_in*>(sa);
            ns.lan_exempt_ipv4.insert(swap32(sin->sin_addr.S_un.S_addr));
        } else if (sa->sa_family == AF_INET6) {
            auto* sin6 = reinterpret_cast<const sockaddr_in6*>(sa);
            std::array<uint8_t, 16> bytes{};
            std::memcpy(bytes.data(), sin6->sin6_addr.u.Byte, 16);
            ns.lan_exempt_ipv6.push_back(bytes);
        }
    };

    for (auto* a = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()); a; a = a->Next) {
        for (auto* gw = a->FirstGatewayAddress; gw; gw = gw->Next) {
            record_sockaddr(gw->Address.lpSockaddr);
        }
        for (auto* dns = a->FirstDnsServerAddress; dns; dns = dns->Next) {
            record_sockaddr(dns->Address.lpSockaddr);
        }
    }
    ns.lan_exempt_loaded = true;
}

bool is_ipv6_loopback(const in6_addr& addr) {
    static constexpr uint8_t kLoop[16] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1};
    return std::memcmp(addr.u.Byte, kLoop, 16) == 0;
}

bool extract_ipv4_mapped_v6(const in6_addr& addr, uint32_t& out_host_ip) {
    static constexpr uint8_t kPfx[12] = {0,0,0,0,0,0,0,0,0,0,0xFF,0xFF};
    if (std::memcmp(addr.u.Byte, kPfx, 12) != 0) return false;
    uint32_t net_ip = 0;
    std::memcpy(&net_ip, addr.u.Byte + 12, 4);
    out_host_ip = swap32(net_ip);
    return true;
}

bool is_ipv6_private_lan(const in6_addr& addr) {
    uint8_t b0 = addr.u.Byte[0];
    uint8_t b1 = addr.u.Byte[1];
    if ((b0 & 0xFEu) == 0xFCu) return true; // fc00::/7 ULA
    if (b0 == 0xFEu && (b1 & 0xC0u) == 0x80u) return true; // fe80::/10 link-local
    return false;
}

bool should_block_sockaddr(const struct sockaddr* name, int namelen, int& out_wsa_err, std::wstring& out_label) {
    auto& st = state();
    if (!name || namelen < static_cast<int>(sizeof(sockaddr))) return false;

    if (name->sa_family == AF_INET && namelen >= static_cast<int>(sizeof(sockaddr_in))) {
        const auto* sin = reinterpret_cast<const sockaddr_in*>(name);
        uint32_t host_ip = swap32(sin->sin_addr.S_un.S_addr);
        uint16_t port = swap16(sin->sin_port);

        if (is_ipv4_loopback(host_ip) && st.filter.is_port_hidden(port)) {
            out_wsa_err = WSAECONNREFUSED;
            out_label = L"loopback:" + std::to_wstring(port);
            return true;
        }
        if (st.filter.net_hide_lan() && is_ipv4_private_lan(host_ip) && port != 53) {
            ensure_lan_exempt_ips_cached();
            if (!is_lan_exempt_ipv4(host_ip)) {
                out_wsa_err = WSAEHOSTUNREACH;
                out_label = L"lan:" + format_ipv4_host(host_ip) + L":" + std::to_wstring(port);
                return true;
            }
        }
        return false;
    }

    if (name->sa_family == AF_INET6 && namelen >= static_cast<int>(sizeof(sockaddr_in6))) {
        const auto* sin6 = reinterpret_cast<const sockaddr_in6*>(name);
        uint16_t port = swap16(sin6->sin6_port);
        uint32_t mapped_v4 = 0;
        if (extract_ipv4_mapped_v6(sin6->sin6_addr, mapped_v4)) {
            if (is_ipv4_loopback(mapped_v4) && st.filter.is_port_hidden(port)) {
                out_wsa_err = WSAECONNREFUSED;
                out_label = L"loopback:" + std::to_wstring(port);
                return true;
            }
            if (st.filter.net_hide_lan() && is_ipv4_private_lan(mapped_v4) && port != 53) {
                ensure_lan_exempt_ips_cached();
                if (!is_lan_exempt_ipv4(mapped_v4)) {
                    out_wsa_err = WSAEHOSTUNREACH;
                    out_label = L"lan:" + format_ipv4_host(mapped_v4) + L":" + std::to_wstring(port);
                    return true;
                }
            }
            return false;
        }
        if (is_ipv6_loopback(sin6->sin6_addr) && st.filter.is_port_hidden(port)) {
            out_wsa_err = WSAECONNREFUSED;
            out_label = L"loopback6:" + std::to_wstring(port);
            return true;
        }
        if (st.filter.net_hide_lan() && is_ipv6_private_lan(sin6->sin6_addr) && port != 53) {
            ensure_lan_exempt_ips_cached();
            if (!is_lan_exempt_ipv6(sin6->sin6_addr)) {
                out_wsa_err = WSAEHOSTUNREACH;
                out_label = L"lan6:" + std::to_wstring(port);
                return true;
            }
        }
    }
    return false;
}

bool adapter_matches_hide(const IP_ADAPTER_ADDRESSES* a) {
    auto& st = state();
    if (a->FriendlyName && st.filter.is_adapter_hidden(to_lower_copy(a->FriendlyName))) return true;
    if (a->Description && st.filter.is_adapter_hidden(to_lower_copy(a->Description))) return true;
    if (a->AdapterName && st.filter.is_adapter_hidden(to_lower_copy(utf8_to_wide(a->AdapterName)))) return true;
    return false;
}

void mask_mac_bytes(BYTE* addr, ULONG len) {
    if (len == 6) {
        std::memcpy(addr, state().filter.fake_mac_bytes(), 6);
    }
}

ULONG WINAPI HookedGetAdaptersAddresses(
    ULONG Family, ULONG Flags, PVOID Reserved,
    PIP_ADAPTER_ADDRESSES AdapterAddresses, PULONG SizePointer) {
    auto& ns = net_state();
    ULONG rc = ns.orig_get_adapters_addresses(Family, Flags, Reserved, AdapterAddresses, SizePointer);
    auto& st = state();
    if (rc != ERROR_SUCCESS || !AdapterAddresses || !st.active.load(std::memory_order_acquire) ||
        ReentrancyGuard::active() || !st.filter.has_adapter_rules()) {
        return rc;
    }

    ReentrancyGuard guard;
    // Never leave the process with zero non-loopback adapters (e.g. inside VMware/VBox/Hyper-V VMs
    // where the sole internet NIC matches hide_adapters): keep the primary active NIC so apps don't
    // falsely conclude the machine is offline.
    IP_ADAPTER_ADDRESSES* preserve_node = nullptr;
    {
        bool has_non_loopback = false;
        bool has_unhidden_non_loopback = false;
        IP_ADAPTER_ADDRESSES* first_non_loopback = nullptr;
        IP_ADAPTER_ADDRESSES* first_up_non_loopback = nullptr;
        for (auto* a = AdapterAddresses; a; a = a->Next) {
            if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            has_non_loopback = true;
            if (!first_non_loopback) first_non_loopback = a;
            if (!first_up_non_loopback && a->OperStatus == IfOperStatusUp) first_up_non_loopback = a;
            if (!adapter_matches_hide(a)) has_unhidden_non_loopback = true;
        }
        if (has_non_loopback && !has_unhidden_non_loopback) {
            preserve_node = first_up_non_loopback ? first_up_non_loopback : first_non_loopback;
        }
    }

    auto should_unlink = [&](const IP_ADAPTER_ADDRESSES* a) {
        return a != preserve_node && adapter_matches_hide(a);
    };

    // Unlink hidden adapters (if head itself matches and has a next node, shift next into head)
    while (AdapterAddresses && should_unlink(AdapterAddresses)) {
        std::wstring label = AdapterAddresses->FriendlyName ? to_lower_copy(AdapterAddresses->FriendlyName) : L"adapter";
        st.audit.record("net", L"adapter:" + label);
        if (!AdapterAddresses->Next) break;
        if (preserve_node == AdapterAddresses->Next) preserve_node = AdapterAddresses;
        IP_ADAPTER_ADDRESSES next_copy = *(AdapterAddresses->Next);
        *AdapterAddresses = next_copy;
    }

    IP_ADAPTER_ADDRESSES* prev = AdapterAddresses;
    IP_ADAPTER_ADDRESSES* cur = AdapterAddresses ? AdapterAddresses->Next : nullptr;
    while (cur) {
        if (should_unlink(cur)) {
            std::wstring label = cur->FriendlyName ? to_lower_copy(cur->FriendlyName) : L"adapter";
            st.audit.record("net", L"adapter:" + label);
            prev->Next = cur->Next;
            cur = cur->Next;
            continue;
        }
        prev = cur;
        cur = cur->Next;
    }

    if (st.filter.net_mask_mac()) {
        for (auto* a = AdapterAddresses; a; a = a->Next) {
            if (a->PhysicalAddressLength == 6) {
                mask_mac_bytes(a->PhysicalAddress, a->PhysicalAddressLength);
                st.audit.record("net", L"mac_masked");
            }
        }
    }
    return rc;
}

ULONG WINAPI HookedGetAdaptersInfo(PIP_ADAPTER_INFO AdapterInfo, PULONG SizePointer) {
    auto& ns = net_state();
    ULONG rc = ns.orig_get_adapters_info(AdapterInfo, SizePointer);
    auto& st = state();
    if (rc != ERROR_SUCCESS || !AdapterInfo || !st.active.load(std::memory_order_acquire) ||
        ReentrancyGuard::active() || !st.filter.has_adapter_rules()) {
        return rc;
    }

    ReentrancyGuard guard;
    auto matches_info = [&](const IP_ADAPTER_INFO* a) {
        return st.filter.is_adapter_hidden(to_lower_copy(utf8_to_wide(a->Description))) ||
               st.filter.is_adapter_hidden(to_lower_copy(utf8_to_wide(a->AdapterName)));
    };

    IP_ADAPTER_INFO* preserve_node = nullptr;
    {
        bool has_unhidden = false;
        for (auto* a = AdapterInfo; a; a = a->Next) {
            if (!matches_info(a)) {
                has_unhidden = true;
                break;
            }
        }
        if (!has_unhidden) preserve_node = AdapterInfo;
    }
    auto should_unlink = [&](const IP_ADAPTER_INFO* a) {
        return a != preserve_node && matches_info(a);
    };

    while (AdapterInfo && should_unlink(AdapterInfo)) {
        st.audit.record("net", L"adapter:" + to_lower_copy(utf8_to_wide(AdapterInfo->Description)));
        if (!AdapterInfo->Next) break;
        if (preserve_node == AdapterInfo->Next) preserve_node = AdapterInfo;
        IP_ADAPTER_INFO next_copy = *(AdapterInfo->Next);
        *AdapterInfo = next_copy;
    }
    IP_ADAPTER_INFO* prev = AdapterInfo;
    IP_ADAPTER_INFO* cur = AdapterInfo ? AdapterInfo->Next : nullptr;
    while (cur) {
        if (should_unlink(cur)) {
            st.audit.record("net", L"adapter:" + to_lower_copy(utf8_to_wide(cur->Description)));
            prev->Next = cur->Next;
            cur = cur->Next;
            continue;
        }
        prev = cur;
        cur = cur->Next;
    }

    if (st.filter.net_mask_mac()) {
        for (auto* a = AdapterInfo; a; a = a->Next) {
            if (a->AddressLength == 6) {
                mask_mac_bytes(a->Address, a->AddressLength);
                st.audit.record("net", L"mac_masked");
            }
        }
    }
    return rc;
}

ULONG WINAPI HookedGetIpNetTable(PMIB_IPNETTABLE IpNetTable, PULONG SizePointer, BOOL Order) {
    auto& ns = net_state();
    ULONG rc = ns.orig_get_ip_net_table(IpNetTable, SizePointer, Order);
    auto& st = state();
    if (rc == NO_ERROR && IpNetTable && st.active.load(std::memory_order_acquire) &&
        !ReentrancyGuard::active() && st.filter.net_hide_arp()) {
        ReentrancyGuard guard;
        if (IpNetTable->dwNumEntries > 0) {
            IpNetTable->dwNumEntries = 0;
            st.audit.record("net", L"arp_table");
        }
    }
    return rc;
}

NTSTATUS NETIOAPI_API_ HookedGetIpNetTable2(ADDRESS_FAMILY Family, PMIB_IPNET_TABLE2* Table) {
    auto& ns = net_state();
    NTSTATUS rc = ns.orig_get_ip_net_table2(Family, Table);
    auto& st = state();
    if (rc == NO_ERROR && Table && *Table && st.active.load(std::memory_order_acquire) &&
        !ReentrancyGuard::active() && st.filter.net_hide_arp()) {
        ReentrancyGuard guard;
        if ((*Table)->NumEntries > 0) {
            (*Table)->NumEntries = 0;
            st.audit.record("net", L"arp_table");
        }
    }
    return rc;
}

template <typename TableT, typename PredFn>
void filter_mib_rows(TableT* tbl, PredFn should_hide) {
    DWORD out_idx = 0;
    for (DWORD i = 0; i < tbl->dwNumEntries; ++i) {
        if (should_hide(tbl->table[i])) continue;
        if (out_idx != i) tbl->table[out_idx] = tbl->table[i];
        ++out_idx;
    }
    tbl->dwNumEntries = out_idx;
}

DWORD WINAPI HookedGetExtendedTcpTable(
    PVOID pTcpTable, PDWORD pdwSize, BOOL bOrder, ULONG ulAf, TCP_TABLE_CLASS TableClass, ULONG Reserved) {
    auto& ns = net_state();
    DWORD rc = ns.orig_get_ext_tcp_table(pTcpTable, pdwSize, bOrder, ulAf, TableClass, Reserved);
    auto& st = state();
    if (rc != NO_ERROR || !pTcpTable || !st.active.load(std::memory_order_acquire) ||
        ReentrancyGuard::active() || !st.filter.has_port_rules()) {
        return rc;
    }

    ReentrancyGuard guard;
    const DWORD self_pid = GetCurrentProcessId();
    auto check_ports = [&](DWORD local_net, DWORD remote_net, DWORD owning_pid) -> bool {
        if (owning_pid != 0 && owning_pid == self_pid) return false;
        uint16_t lp = swap16(static_cast<uint16_t>(local_net & 0xFFFFu));
        uint16_t rp = swap16(static_cast<uint16_t>(remote_net & 0xFFFFu));
        if (st.filter.is_port_hidden(lp)) {
            st.audit.record("net", L"tcp_port:" + std::to_wstring(lp));
            return true;
        }
        if (st.filter.is_port_hidden(rp)) {
            st.audit.record("net", L"tcp_port:" + std::to_wstring(rp));
            return true;
        }
        return false;
    };

    if (ulAf == AF_INET) {
        if (TableClass == TCP_TABLE_OWNER_PID_LISTENER || TableClass == TCP_TABLE_OWNER_PID_CONNECTIONS ||
            TableClass == TCP_TABLE_OWNER_PID_ALL) {
            filter_mib_rows(static_cast<PMIB_TCPTABLE_OWNER_PID>(pTcpTable),
                            [&](const MIB_TCPROW_OWNER_PID& r) { return check_ports(r.dwLocalPort, r.dwRemotePort, r.dwOwningPid); });
        } else if (TableClass == TCP_TABLE_OWNER_MODULE_LISTENER || TableClass == TCP_TABLE_OWNER_MODULE_CONNECTIONS ||
                   TableClass == TCP_TABLE_OWNER_MODULE_ALL) {
            filter_mib_rows(static_cast<PMIB_TCPTABLE_OWNER_MODULE>(pTcpTable),
                            [&](const MIB_TCPROW_OWNER_MODULE& r) { return check_ports(r.dwLocalPort, r.dwRemotePort, r.dwOwningPid); });
        } else if (TableClass == TCP_TABLE_BASIC_LISTENER || TableClass == TCP_TABLE_BASIC_CONNECTIONS ||
                   TableClass == TCP_TABLE_BASIC_ALL) {
            filter_mib_rows(static_cast<PMIB_TCPTABLE>(pTcpTable),
                            [&](const MIB_TCPROW& r) { return check_ports(r.dwLocalPort, r.dwRemotePort, 0); });
        }
    } else if (ulAf == AF_INET6) {
        if (TableClass == TCP_TABLE_OWNER_PID_LISTENER || TableClass == TCP_TABLE_OWNER_PID_CONNECTIONS ||
            TableClass == TCP_TABLE_OWNER_PID_ALL) {
            filter_mib_rows(static_cast<PMIB_TCP6TABLE_OWNER_PID>(pTcpTable),
                            [&](const MIB_TCP6ROW_OWNER_PID& r) { return check_ports(r.dwLocalPort, r.dwRemotePort, r.dwOwningPid); });
        } else if (TableClass == TCP_TABLE_OWNER_MODULE_LISTENER || TableClass == TCP_TABLE_OWNER_MODULE_CONNECTIONS ||
                   TableClass == TCP_TABLE_OWNER_MODULE_ALL) {
            filter_mib_rows(static_cast<PMIB_TCP6TABLE_OWNER_MODULE>(pTcpTable),
                            [&](const MIB_TCP6ROW_OWNER_MODULE& r) { return check_ports(r.dwLocalPort, r.dwRemotePort, r.dwOwningPid); });
        }
    }
    return rc;
}

DWORD WINAPI HookedGetExtendedUdpTable(
    PVOID pUdpTable, PDWORD pdwSize, BOOL bOrder, ULONG ulAf, UDP_TABLE_CLASS TableClass, ULONG Reserved) {
    auto& ns = net_state();
    DWORD rc = ns.orig_get_ext_udp_table(pUdpTable, pdwSize, bOrder, ulAf, TableClass, Reserved);
    auto& st = state();
    if (rc != NO_ERROR || !pUdpTable || !st.active.load(std::memory_order_acquire) ||
        ReentrancyGuard::active() || !st.filter.has_port_rules()) {
        return rc;
    }

    ReentrancyGuard guard;
    const DWORD self_pid = GetCurrentProcessId();
    auto check_port = [&](DWORD local_net, DWORD owning_pid) -> bool {
        if (owning_pid != 0 && owning_pid == self_pid) return false;
        uint16_t lp = swap16(static_cast<uint16_t>(local_net & 0xFFFFu));
        if (st.filter.is_port_hidden(lp)) {
            st.audit.record("net", L"udp_port:" + std::to_wstring(lp));
            return true;
        }
        return false;
    };

    if (ulAf == AF_INET) {
        if (TableClass == UDP_TABLE_OWNER_PID) {
            filter_mib_rows(static_cast<PMIB_UDPTABLE_OWNER_PID>(pUdpTable),
                            [&](const MIB_UDPROW_OWNER_PID& r) { return check_port(r.dwLocalPort, r.dwOwningPid); });
        } else if (TableClass == UDP_TABLE_OWNER_MODULE) {
            filter_mib_rows(static_cast<PMIB_UDPTABLE_OWNER_MODULE>(pUdpTable),
                            [&](const MIB_UDPROW_OWNER_MODULE& r) { return check_port(r.dwLocalPort, r.dwOwningPid); });
        } else if (TableClass == UDP_TABLE_BASIC) {
            filter_mib_rows(static_cast<PMIB_UDPTABLE>(pUdpTable),
                            [&](const MIB_UDPROW& r) { return check_port(r.dwLocalPort, 0); });
        }
    } else if (ulAf == AF_INET6) {
        if (TableClass == UDP_TABLE_OWNER_PID) {
            filter_mib_rows(static_cast<PMIB_UDP6TABLE_OWNER_PID>(pUdpTable),
                            [&](const MIB_UDP6ROW_OWNER_PID& r) { return check_port(r.dwLocalPort, r.dwOwningPid); });
        } else if (TableClass == UDP_TABLE_OWNER_MODULE) {
            filter_mib_rows(static_cast<PMIB_UDP6TABLE_OWNER_MODULE>(pUdpTable),
                            [&](const MIB_UDP6ROW_OWNER_MODULE& r) { return check_port(r.dwLocalPort, r.dwOwningPid); });
        }
    }
    return rc;
}

DWORD WINAPI HookedIcmpSendEcho(
    HANDLE IcmpHandle, IPAddr DestinationAddress, LPVOID RequestData, WORD RequestSize,
    PIP_OPTION_INFORMATION RequestOptions, LPVOID ReplyBuffer, DWORD ReplySize, DWORD Timeout) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() && st.filter.net_hide_lan()) {
        ReentrancyGuard guard;
        uint32_t host_ip = swap32(DestinationAddress);
        if (is_ipv4_private_lan(host_ip)) {
            ensure_lan_exempt_ips_cached();
            if (!is_lan_exempt_ipv4(host_ip)) {
                st.audit.record("net", L"icmp:" + format_ipv4_host(host_ip));
                SetLastError(IP_DEST_HOST_UNREACHABLE);
                return 0;
            }
        }
    }
    return net_state().orig_icmp_send_echo(
        IcmpHandle, DestinationAddress, RequestData, RequestSize, RequestOptions, ReplyBuffer, ReplySize, Timeout);
}

DWORD WINAPI HookedIcmpSendEcho2(
    HANDLE IcmpHandle, HANDLE Event, PIO_APC_ROUTINE ApcRoutine, PVOID ApcContext,
    IPAddr DestinationAddress, LPVOID RequestData, WORD RequestSize,
    PIP_OPTION_INFORMATION RequestOptions, LPVOID ReplyBuffer, DWORD ReplySize, DWORD Timeout) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() && st.filter.net_hide_lan()) {
        ReentrancyGuard guard;
        uint32_t host_ip = swap32(DestinationAddress);
        if (is_ipv4_private_lan(host_ip)) {
            ensure_lan_exempt_ips_cached();
            if (!is_lan_exempt_ipv4(host_ip)) {
                st.audit.record("net", L"icmp:" + format_ipv4_host(host_ip));
                SetLastError(IP_DEST_HOST_UNREACHABLE);
                return 0;
            }
        }
    }
    return net_state().orig_icmp_send_echo2(
        IcmpHandle, Event, ApcRoutine, ApcContext, DestinationAddress, RequestData, RequestSize,
        RequestOptions, ReplyBuffer, ReplySize, Timeout);
}

int WSAAPI HookedConnect(SOCKET s, const struct sockaddr* name, int namelen) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() &&
        (st.filter.has_port_rules() || st.filter.net_hide_lan())) {
        ReentrancyGuard guard;
        int wsa_err = 0;
        std::wstring label;
        if (should_block_sockaddr(name, namelen, wsa_err, label)) {
            st.audit.record("net", label);
            if (net_state().fn_wsa_set_last_error) net_state().fn_wsa_set_last_error(wsa_err);
            SetLastError(static_cast<DWORD>(wsa_err));
            return SOCKET_ERROR;
        }
    }
    return net_state().orig_connect(s, name, namelen);
}

int WSAAPI HookedWSAConnect(
    SOCKET s, const struct sockaddr* name, int namelen,
    LPWSABUF lpCallerData, LPWSABUF lpCalleeData, LPQOS lpSQOS, LPQOS lpGQOS) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() &&
        (st.filter.has_port_rules() || st.filter.net_hide_lan())) {
        ReentrancyGuard guard;
        int wsa_err = 0;
        std::wstring label;
        if (should_block_sockaddr(name, namelen, wsa_err, label)) {
            st.audit.record("net", label);
            if (net_state().fn_wsa_set_last_error) net_state().fn_wsa_set_last_error(wsa_err);
            SetLastError(static_cast<DWORD>(wsa_err));
            return SOCKET_ERROR;
        }
    }
    return net_state().orig_wsa_connect(s, name, namelen, lpCallerData, lpCalleeData, lpSQOS, lpGQOS);
}

BOOL PASCAL HookedConnectEx(
    SOCKET s, const struct sockaddr* name, int namelen, PVOID lpSendBuffer,
    DWORD dwSendDataLength, LPDWORD lpdwBytesSent, LPOVERLAPPED lpOverlapped) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() &&
        (st.filter.has_port_rules() || st.filter.net_hide_lan())) {
        ReentrancyGuard guard;
        int wsa_err = 0;
        std::wstring label;
        if (should_block_sockaddr(name, namelen, wsa_err, label)) {
            st.audit.record("net", label);
            if (net_state().fn_wsa_set_last_error) net_state().fn_wsa_set_last_error(wsa_err);
            SetLastError(static_cast<DWORD>(wsa_err));
            return FALSE;
        }
    }
    return net_state().orig_connect_ex(s, name, namelen, lpSendBuffer, dwSendDataLength, lpdwBytesSent, lpOverlapped);
}

int WSAAPI HookedWSAIoctl(
    SOCKET s, DWORD dwIoControlCode, LPVOID lpvInBuffer, DWORD cbInBuffer,
    LPVOID lpvOutBuffer, DWORD cbOutBuffer, LPDWORD lpcbBytesReturned,
    LPWSAOVERLAPPED lpOverlapped, LPWSAOVERLAPPED_COMPLETION_ROUTINE lpCompletionRoutine) {
    auto& ns = net_state();
    int rc = ns.orig_wsa_ioctl(
        s, dwIoControlCode, lpvInBuffer, cbInBuffer, lpvOutBuffer, cbOutBuffer,
        lpcbBytesReturned, lpOverlapped, lpCompletionRoutine);

    static constexpr GUID kWsaidConnectEx = WSAID_CONNECTEX;
    if (rc == 0 && dwIoControlCode == SIO_GET_EXTENSION_FUNCTION_POINTER &&
        lpvInBuffer && cbInBuffer == sizeof(GUID) &&
        lpvOutBuffer && cbOutBuffer >= sizeof(LPFN_CONNECTEX) &&
        std::memcmp(lpvInBuffer, &kWsaidConnectEx, sizeof(GUID)) == 0) {
        auto* fn_out = reinterpret_cast<LPFN_CONNECTEX*>(lpvOutBuffer);
        if (*fn_out && *fn_out != HookedConnectEx) {
            ns.orig_connect_ex = *fn_out;
            *fn_out = HookedConnectEx;
        }
    }
    return rc;
}

BOOL WINAPI HookedWinHttpGetIEProxy(WINHTTP_CURRENT_USER_IE_PROXY_CONFIG* pProxyConfig) {
    auto& st = state();
    if (pProxyConfig && st.active.load(std::memory_order_acquire) &&
        !ReentrancyGuard::active() && st.filter.net_hide_proxy()) {
        ReentrancyGuard guard;
        pProxyConfig->fAutoDetect = FALSE;
        pProxyConfig->lpszAutoConfigUrl = nullptr;
        pProxyConfig->lpszProxy = nullptr;
        pProxyConfig->lpszProxyBypass = nullptr;
        st.audit.record("net", L"winhttp_ie_proxy");
        return TRUE;
    }
    return net_state().orig_winhttp_ie_proxy(pProxyConfig);
}

BOOL WINAPI HookedWinHttpGetDefaultProxy(WINHTTP_PROXY_INFO* pProxyInfo) {
    auto& st = state();
    if (pProxyInfo && st.active.load(std::memory_order_acquire) &&
        !ReentrancyGuard::active() && st.filter.net_hide_proxy()) {
        ReentrancyGuard guard;
        pProxyInfo->dwAccessType = WINHTTP_ACCESS_TYPE_NO_PROXY;
        pProxyInfo->lpszProxy = nullptr;
        pProxyInfo->lpszProxyBypass = nullptr;
        st.audit.record("net", L"winhttp_default_proxy");
        return TRUE;
    }
    return net_state().orig_winhttp_def_proxy(pProxyInfo);
}

bool is_proxy_env_name(std::wstring_view name) {
    std::wstring low = to_lower_copy(name);
    return low == L"http_proxy" || low == L"https_proxy" || low == L"all_proxy" || low == L"no_proxy";
}

int WSAAPI HookedGetHostNameA(char* name, int namelen) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() &&
        st.filter.has_fake_computer_name()) {
        ReentrancyGuard guard;
        std::string fake = wide_to_utf8(st.filter.fake_computer_name());
        if (!name || namelen <= static_cast<int>(fake.size())) {
            if (net_state().fn_wsa_set_last_error) net_state().fn_wsa_set_last_error(WSAEFAULT);
            return SOCKET_ERROR;
        }
        std::memcpy(name, fake.c_str(), fake.size() + 1);
        st.audit.record("fp", L"spoof:ComputerName");
        return 0;
    }
    return net_state().orig_gethostname_a(name, namelen);
}

int WSAAPI HookedGetHostNameW(PWSTR name, int namelen) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() &&
        st.filter.has_fake_computer_name()) {
        ReentrancyGuard guard;
        const auto& fake = st.filter.fake_computer_name();
        if (!name || namelen <= static_cast<int>(fake.size())) {
            if (net_state().fn_wsa_set_last_error) net_state().fn_wsa_set_last_error(WSAEFAULT);
            return SOCKET_ERROR;
        }
        std::memcpy(name, fake.c_str(), (fake.size() + 1) * sizeof(wchar_t));
        st.audit.record("fp", L"spoof:ComputerName");
        return 0;
    }
    return net_state().orig_gethostname_w(name, namelen);
}

DWORD WINAPI HookedGetEnvVarW(LPCWSTR lpName, LPWSTR lpBuffer, DWORD nSize) {
    auto& st = state();
    if (lpName && st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active()) {
        if (st.filter.has_fake_computer_name() && to_lower_copy(lpName) == L"computername") {
            ReentrancyGuard guard;
            const auto& fake = st.filter.fake_computer_name();
            DWORD needed = static_cast<DWORD>(fake.size() + 1);
            st.audit.record("fp", L"spoof:ComputerName");
            if (!lpBuffer || nSize < needed) return needed;
            std::memcpy(lpBuffer, fake.c_str(), static_cast<size_t>(needed) * sizeof(wchar_t));
            return static_cast<DWORD>(fake.size());
        }
        if (st.filter.net_hide_proxy() && is_proxy_env_name(lpName)) {
            ReentrancyGuard guard;
            st.audit.record("net", L"env:" + to_lower_copy(lpName));
            SetLastError(ERROR_ENVVAR_NOT_FOUND);
            return 0;
        }
    }
    return net_state().orig_get_env_w(lpName, lpBuffer, nSize);
}

DWORD WINAPI HookedGetEnvVarA(LPCSTR lpName, LPSTR lpBuffer, DWORD nSize) {
    auto& st = state();
    if (lpName && st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active()) {
        std::wstring w = utf8_to_wide(lpName);
        std::wstring low = to_lower_copy(w);
        if (st.filter.has_fake_computer_name() && low == L"computername") {
            ReentrancyGuard guard;
            std::string fake = wide_to_utf8(st.filter.fake_computer_name());
            DWORD needed = static_cast<DWORD>(fake.size() + 1);
            st.audit.record("fp", L"spoof:ComputerName");
            if (!lpBuffer || nSize < needed) return needed;
            std::memcpy(lpBuffer, fake.c_str(), needed);
            return static_cast<DWORD>(fake.size());
        }
        if (st.filter.net_hide_proxy() && is_proxy_env_name(w)) {
            ReentrancyGuard guard;
            st.audit.record("net", L"env:" + low);
            SetLastError(ERROR_ENVVAR_NOT_FOUND);
            return 0;
        }
    }
    return net_state().orig_get_env_a(lpName, lpBuffer, nSize);
}

void try_hook_iphlpapi(HMODULE hMod) {
    auto& st = state();
    auto& ns = net_state();
    if (!hMod || ns.iphlpapi_hooked) return;
    if (!st.filter.has_adapter_rules() && !st.filter.net_hide_arp() &&
        !st.filter.has_port_rules() && !st.filter.net_hide_lan()) {
        return;
    }

    if (st.filter.has_adapter_rules()) {
        ns.orig_get_adapters_addresses = reinterpret_cast<FnGetAdaptersAddresses>(GetProcAddress(hMod, "GetAdaptersAddresses"));
        ns.orig_get_adapters_info = reinterpret_cast<FnGetAdaptersInfo>(GetProcAddress(hMod, "GetAdaptersInfo"));
    }
    if (st.filter.net_hide_arp()) {
        ns.orig_get_ip_net_table = reinterpret_cast<FnGetIpNetTable>(GetProcAddress(hMod, "GetIpNetTable"));
        ns.orig_get_ip_net_table2 = reinterpret_cast<FnGetIpNetTable2>(GetProcAddress(hMod, "GetIpNetTable2"));
    }
    if (st.filter.has_port_rules()) {
        ns.orig_get_ext_tcp_table = reinterpret_cast<FnGetExtendedTcpTable>(GetProcAddress(hMod, "GetExtendedTcpTable"));
        ns.orig_get_ext_udp_table = reinterpret_cast<FnGetExtendedUdpTable>(GetProcAddress(hMod, "GetExtendedUdpTable"));
    }
    if (st.filter.net_hide_lan()) {
        ns.orig_icmp_send_echo = reinterpret_cast<FnIcmpSendEcho>(GetProcAddress(hMod, "IcmpSendEcho"));
        ns.orig_icmp_send_echo2 = reinterpret_cast<FnIcmpSendEcho2>(GetProcAddress(hMod, "IcmpSendEcho2"));
    }

    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    if (ns.orig_get_adapters_addresses) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_get_adapters_addresses), HookedGetAdaptersAddresses);
    if (ns.orig_get_adapters_info) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_get_adapters_info), HookedGetAdaptersInfo);
    if (ns.orig_get_ip_net_table) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_get_ip_net_table), HookedGetIpNetTable);
    if (ns.orig_get_ip_net_table2) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_get_ip_net_table2), HookedGetIpNetTable2);
    if (ns.orig_get_ext_tcp_table) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_get_ext_tcp_table), HookedGetExtendedTcpTable);
    if (ns.orig_get_ext_udp_table) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_get_ext_udp_table), HookedGetExtendedUdpTable);
    if (ns.orig_icmp_send_echo) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_icmp_send_echo), HookedIcmpSendEcho);
    if (ns.orig_icmp_send_echo2) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_icmp_send_echo2), HookedIcmpSendEcho2);
    if (DetourTransactionCommit() == NO_ERROR) {
        ns.iphlpapi_hooked = true;
    }
}

void try_hook_ws2(HMODULE hMod) {
    auto& st = state();
    auto& ns = net_state();
    if (!hMod || ns.ws2_hooked) return;
    const bool need_connect = st.filter.has_port_rules() || st.filter.net_hide_lan();
    const bool need_host = st.filter.has_fake_computer_name();
    if (!need_connect && !need_host) return;

    ns.fn_wsa_set_last_error = reinterpret_cast<FnWSASetLastError>(GetProcAddress(hMod, "WSASetLastError"));
    if (need_connect) {
        ns.orig_connect = reinterpret_cast<FnConnect>(GetProcAddress(hMod, "connect"));
        ns.orig_wsa_connect = reinterpret_cast<FnWSAConnect>(GetProcAddress(hMod, "WSAConnect"));
        ns.orig_wsa_ioctl = reinterpret_cast<FnWSAIoctl>(GetProcAddress(hMod, "WSAIoctl"));
    }
    if (need_host) {
        ns.orig_gethostname_a = reinterpret_cast<FnGetHostNameA>(GetProcAddress(hMod, "gethostname"));
        ns.orig_gethostname_w = reinterpret_cast<FnGetHostNameW>(GetProcAddress(hMod, "GetHostNameW"));
    }

    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    if (ns.orig_connect) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_connect), HookedConnect);
    if (ns.orig_wsa_connect) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_wsa_connect), HookedWSAConnect);
    if (ns.orig_wsa_ioctl) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_wsa_ioctl), HookedWSAIoctl);
    if (ns.orig_gethostname_a) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_gethostname_a), HookedGetHostNameA);
    if (ns.orig_gethostname_w) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_gethostname_w), HookedGetHostNameW);
    if (DetourTransactionCommit() == NO_ERROR) {
        ns.ws2_hooked = true;
    }
}

void try_hook_winhttp(HMODULE hMod) {
    auto& st = state();
    auto& ns = net_state();
    if (!hMod || ns.winhttp_hooked || !st.filter.net_hide_proxy()) return;

    ns.orig_winhttp_ie_proxy = reinterpret_cast<FnWinHttpGetIEProxy>(
        GetProcAddress(hMod, "WinHttpGetIEProxyConfigForCurrentUser"));
    ns.orig_winhttp_def_proxy = reinterpret_cast<FnWinHttpGetDefaultProxy>(
        GetProcAddress(hMod, "WinHttpGetDefaultProxyConfiguration"));

    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    if (ns.orig_winhttp_ie_proxy) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_winhttp_ie_proxy), HookedWinHttpGetIEProxy);
    if (ns.orig_winhttp_def_proxy) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_winhttp_def_proxy), HookedWinHttpGetDefaultProxy);
    if (DetourTransactionCommit() == NO_ERROR) {
        ns.winhttp_hooked = true;
    }
}

VOID CALLBACK on_ldr_dll_notification(
    ULONG reason,
    const LDR_DLL_NOTIFICATION_DATA_T* data,
    PVOID /*ctx*/) {
    if (reason != kLdrDllNotificationReasonLoaded || !data || !data->Loaded.BaseDllName ||
        !data->Loaded.BaseDllName->Buffer || !data->Loaded.DllBase) {
        return;
    }
    std::wstring_view name(data->Loaded.BaseDllName->Buffer,
                           data->Loaded.BaseDllName->Length / sizeof(wchar_t));
    std::wstring low = to_lower_copy(name);
    HMODULE hMod = static_cast<HMODULE>(data->Loaded.DllBase);

    auto& ns = net_state();
    std::lock_guard<std::mutex> lk(ns.mu);
    if (low == L"iphlpapi.dll") {
        try_hook_iphlpapi(hMod);
    } else if (low == L"ws2_32.dll") {
        try_hook_ws2(hMod);
    } else if (low == L"winhttp.dll") {
        try_hook_winhttp(hMod);
    }
}

} // namespace

void install_net_hooks() {
    auto& st = state();
    if (!st.filter.has_net_rules() && !st.filter.has_fake_computer_name()) return;

    auto& ns = net_state();
    std::lock_guard<std::mutex> lk(ns.mu);

    // 1. Hook proxy / computername environment variables on kernelbase.dll (already loaded at OEP)
    if ((st.filter.net_hide_proxy() || st.filter.has_fake_computer_name()) && !ns.env_hooked) {
        HMODULE hKb = GetModuleHandleW(L"kernelbase.dll");
        if (!hKb) hKb = GetModuleHandleW(L"kernel32.dll");
        if (hKb) {
            ns.orig_get_env_w = reinterpret_cast<FnGetEnvVarW>(GetProcAddress(hKb, "GetEnvironmentVariableW"));
            ns.orig_get_env_a = reinterpret_cast<FnGetEnvVarA>(GetProcAddress(hKb, "GetEnvironmentVariableA"));
            DetourTransactionBegin();
            DetourUpdateThread(GetCurrentThread());
            if (ns.orig_get_env_w) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_get_env_w), HookedGetEnvVarW);
            if (ns.orig_get_env_a) DetourAttach(reinterpret_cast<PVOID*>(&ns.orig_get_env_a), HookedGetEnvVarA);
            if (DetourTransactionCommit() == NO_ERROR) {
                ns.env_hooked = true;
            }
        }
    }

    // 2. Attach immediately to any network DLLs already loaded in the process
    try_hook_iphlpapi(GetModuleHandleW(L"iphlpapi.dll"));
    try_hook_ws2(GetModuleHandleW(L"ws2_32.dll"));
    try_hook_winhttp(GetModuleHandleW(L"winhttp.dll"));

    // 3. Register LdrRegisterDllNotification for late-loaded network DLLs
    HMODULE hNt = GetModuleHandleW(L"ntdll.dll");
    if (hNt && !ns.ldr_cookie) {
        auto reg_fn = reinterpret_cast<FnLdrRegisterDllNotification>(
            GetProcAddress(hNt, "LdrRegisterDllNotification"));
        if (reg_fn) {
            reg_fn(0, on_ldr_dll_notification, nullptr, &ns.ldr_cookie);
        }
    }
}

void uninstall_net_hooks() {
    auto& ns = net_state();
    PVOID cookie = nullptr;
    {
        std::lock_guard<std::mutex> lk(ns.mu);
        cookie = ns.ldr_cookie;
        ns.ldr_cookie = nullptr;
    }
    if (cookie) {
        HMODULE hNt = GetModuleHandleW(L"ntdll.dll");
        if (hNt) {
            auto unreg_fn = reinterpret_cast<FnLdrUnregisterDllNotification>(
                GetProcAddress(hNt, "LdrUnregisterDllNotification"));
            if (unreg_fn) unreg_fn(cookie);
        }
    }
}

} // namespace bridle::hook
