#include "hook/hook_state.hpp"
#include "hook/guard.hpp"

#include <detours.h>
#include <cstring>
#include <string>
#include <vector>

namespace bridle::hook {

namespace {

std::wstring query_key_handle_path(HANDLE hKey) {
    auto& st = state();
    if (!hKey || !st.nt_query_key) return {};

    ULONG needed = 0;
    std::vector<uint8_t> buf(1024);
    NTSTATUS rc = st.nt_query_key(hKey, nt::kKeyNameInformation, buf.data(), static_cast<ULONG>(buf.size()), &needed);
    if (rc == nt::kStatusBufferOverflow || rc == nt::kStatusInfoLengthMismatch) {
        if (needed > 65536) return {};
        buf.resize(needed + 16);
        rc = st.nt_query_key(hKey, nt::kKeyNameInformation, buf.data(), static_cast<ULONG>(buf.size()), &needed);
    }
    if (!NT_SUCCESS(rc)) return {};

    const auto* info = reinterpret_cast<const nt::KEY_NAME_INFORMATION_T*>(buf.data());
    if (info->NameLength == 0 || info->NameLength > buf.size()) return {};
    return normalize_reg_path(std::wstring_view(info->Name, info->NameLength / sizeof(wchar_t)));
}

std::wstring resolve_reg_oa_path(POBJECT_ATTRIBUTES oa) {
    if (!oa || !oa->ObjectName || !oa->ObjectName->Buffer || oa->ObjectName->Length == 0) {
        return {};
    }
    std::wstring_view rel(oa->ObjectName->Buffer, oa->ObjectName->Length / sizeof(wchar_t));
    if (oa->RootDirectory) {
        std::wstring root = query_key_handle_path(oa->RootDirectory);
        if (root.empty()) return {};
        std::wstring combined = root;
        if (!combined.empty() && combined.back() != L'\\' && !rel.empty() && rel.front() != L'\\') {
            combined.push_back(L'\\');
        }
        combined.append(rel);
        return normalize_reg_path(combined);
    }
    return normalize_reg_path(rel);
}

bool extract_enum_key_name(ULONG info_class, const void* buf, std::wstring_view& out_name) {
    if (!buf) return false;
    if (info_class == nt::kKeyBasicInformation) {
        const auto* e = static_cast<const nt::KEY_BASIC_INFORMATION_T*>(buf);
        out_name = std::wstring_view(e->Name, e->NameLength / sizeof(wchar_t));
        return true;
    }
    if (info_class == nt::kKeyNodeInformation) {
        const auto* e = static_cast<const nt::KEY_NODE_INFORMATION_T*>(buf);
        out_name = std::wstring_view(e->Name, e->NameLength / sizeof(wchar_t));
        return true;
    }
    return false;
}

} // namespace

NTSTATUS NTAPI HookedNtCreateKey(
    PHANDLE KeyHandle,
    ACCESS_MASK DesiredAccess,
    POBJECT_ATTRIBUTES ObjectAttributes,
    ULONG TitleIndex,
    PUNICODE_STRING Class,
    ULONG CreateOptions,
    PULONG Disposition) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() && st.filter.has_reg_rules()) {
        ReentrancyGuard guard;
        std::wstring path = resolve_reg_oa_path(ObjectAttributes);
        if (!path.empty() && st.filter.is_reg_hidden(path)) {
            st.audit.record("reg", path);
            return static_cast<NTSTATUS>(0xC0000022L); // STATUS_ACCESS_DENIED
        }
    }
    return st.orig_nt_create_key(KeyHandle, DesiredAccess, ObjectAttributes, TitleIndex, Class, CreateOptions, Disposition);
}

NTSTATUS NTAPI HookedNtOpenKey(PHANDLE KeyHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() && st.filter.has_reg_rules()) {
        ReentrancyGuard guard;
        std::wstring path = resolve_reg_oa_path(ObjectAttributes);
        if (!path.empty() && st.filter.is_reg_hidden(path)) {
            st.audit.record("reg", path);
            return nt::kStatusObjectNameNotFound;
        }
    }
    return st.orig_nt_open_key(KeyHandle, DesiredAccess, ObjectAttributes);
}

NTSTATUS NTAPI HookedNtOpenKeyEx(PHANDLE KeyHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, ULONG OpenOptions) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() && st.filter.has_reg_rules()) {
        ReentrancyGuard guard;
        std::wstring path = resolve_reg_oa_path(ObjectAttributes);
        if (!path.empty() && st.filter.is_reg_hidden(path)) {
            st.audit.record("reg", path);
            return nt::kStatusObjectNameNotFound;
        }
    }
    return st.orig_nt_open_key_ex(KeyHandle, DesiredAccess, ObjectAttributes, OpenOptions);
}

NTSTATUS NTAPI HookedNtEnumerateKey(
    HANDLE KeyHandle,
    ULONG Index,
    ULONG KeyInformationClass,
    PVOID KeyInformation,
    ULONG Length,
    PULONG ResultLength) {
    auto& st = state();
    if (!st.active.load(std::memory_order_acquire) || ReentrancyGuard::active() || !st.filter.has_reg_rules()) {
        return st.orig_nt_enumerate_key(KeyHandle, Index, KeyInformationClass, KeyInformation, Length, ResultLength);
    }

    ReentrancyGuard guard;
    std::wstring parent = query_key_handle_path(KeyHandle);
    if (parent.empty()) {
        return st.orig_nt_enumerate_key(KeyHandle, Index, KeyInformationClass, KeyInformation, Length, ResultLength);
    }

    // Map caller's visible index onto the real underlying index by skipping hidden subkeys.
    ULONG visible = 0;
    std::vector<uint8_t> probe(512);

    for (ULONG real_idx = 0; real_idx < 65536; ++real_idx) {
        ULONG probe_len = 0;
        NTSTATUS rc = st.orig_nt_enumerate_key(
            KeyHandle, real_idx, nt::kKeyBasicInformation,
            probe.data(), static_cast<ULONG>(probe.size()), &probe_len);
        if (rc == nt::kStatusBufferOverflow || rc == nt::kStatusInfoLengthMismatch) {
            if (probe_len > 65536) return rc;
            probe.resize(probe_len + 16);
            rc = st.orig_nt_enumerate_key(
                KeyHandle, real_idx, nt::kKeyBasicInformation,
                probe.data(), static_cast<ULONG>(probe.size()), &probe_len);
        }
        if (rc == nt::kStatusNoMoreEntries) {
            return nt::kStatusNoMoreEntries;
        }
        if (!NT_SUCCESS(rc)) {
            return st.orig_nt_enumerate_key(KeyHandle, real_idx, KeyInformationClass, KeyInformation, Length, ResultLength);
        }

        std::wstring_view subname;
        bool hidden = false;
        if (extract_enum_key_name(nt::kKeyBasicInformation, probe.data(), subname)) {
            std::wstring full = parent + L"\\" + to_lower_copy(subname);
            if (st.filter.is_reg_hidden(full)) {
                hidden = true;
                if (visible == Index) {
                    st.audit.record("reg", full);
                }
            }
        }
        if (hidden) continue;

        if (visible == Index) {
            return st.orig_nt_enumerate_key(KeyHandle, real_idx, KeyInformationClass, KeyInformation, Length, ResultLength);
        }
        ++visible;
    }

    return nt::kStatusNoMoreEntries;
}

NTSTATUS NTAPI HookedNtQueryValueKey(
    HANDLE KeyHandle,
    PUNICODE_STRING ValueName,
    ULONG KeyValueInformationClass,
    PVOID KeyValueInformation,
    ULONG Length,
    PULONG ResultLength) {
    auto& st = state();
    NTSTATUS status = st.orig_nt_query_value_key(
        KeyHandle, ValueName, KeyValueInformationClass, KeyValueInformation, Length, ResultLength);

    if (!st.active.load(std::memory_order_acquire) || ReentrancyGuard::active() ||
        (!st.filter.has_fake_machine_guid() && !st.filter.has_fake_product_id() && !st.filter.has_fake_computer_name()) ||
        !ValueName || !ValueName->Buffer) {
        return status;
    }

    std::wstring_view val_name(ValueName->Buffer, ValueName->Length / sizeof(wchar_t));
    const bool maybe_guid = (val_name.size() == 11 && st.filter.has_fake_machine_guid());
    const bool maybe_prod = (val_name.size() == 9 && st.filter.has_fake_product_id());
    const bool maybe_comp = ((val_name.size() == 12 || val_name.size() == 8 || val_name.size() == 11) &&
                             st.filter.has_fake_computer_name());
    if (!maybe_guid && !maybe_prod && !maybe_comp) {
        return status;
    }

    std::wstring low_name = to_lower_copy(val_name);
    const bool is_guid = (maybe_guid && low_name == L"machineguid");
    const bool is_prod = (maybe_prod && low_name == L"productid");
    const bool is_comp_val = (maybe_comp && (low_name == L"computername" || low_name == L"hostname" || low_name == L"nv hostname"));
    if (!is_guid && !is_prod && !is_comp_val) {
        return status;
    }

    if (!NT_SUCCESS(status) && status != nt::kStatusBufferOverflow && status != nt::kStatusInfoLengthMismatch) {
        return status;
    }

    ReentrancyGuard guard;
    std::wstring key_path = query_key_handle_path(KeyHandle);
    const std::wstring* fake_val = nullptr;
    const wchar_t* audit_tag = nullptr;
    if (is_guid &&
        (key_path == L"\\registry\\machine\\software\\microsoft\\cryptography" ||
         key_path == L"\\registry\\machine\\software\\wow6432node\\microsoft\\cryptography")) {
        fake_val = &st.filter.fake_machine_guid();
        audit_tag = L"spoof:MachineGuid";
    } else if (is_prod &&
               (key_path == L"\\registry\\machine\\software\\microsoft\\windows nt\\currentversion" ||
                key_path == L"\\registry\\machine\\software\\wow6432node\\microsoft\\windows nt\\currentversion")) {
        fake_val = &st.filter.fake_product_id();
        audit_tag = L"spoof:ProductId";
    } else if (is_comp_val &&
               (key_path.find(L"\\control\\computername\\") != std::wstring::npos ||
                key_path.find(L"\\services\\tcpip\\parameters") != std::wstring::npos)) {
        fake_val = &st.filter.fake_computer_name();
        audit_tag = L"spoof:ComputerName";
    }
    if (!fake_val) {
        return status;
    }

    const ULONG data_bytes = static_cast<ULONG>((fake_val->size() + 1) * sizeof(wchar_t));

    if (KeyValueInformationClass == nt::kKeyValuePartialInformation) {
        const ULONG hdr_bytes = static_cast<ULONG>(offsetof(nt::KEY_VALUE_PARTIAL_INFORMATION_T, Data));
        const ULONG needed = hdr_bytes + data_bytes;
        if (ResultLength) *ResultLength = needed;
        if (!KeyValueInformation || Length < needed) {
            return nt::kStatusBufferOverflow;
        }
        auto* out = static_cast<nt::KEY_VALUE_PARTIAL_INFORMATION_T*>(KeyValueInformation);
        out->TitleIndex = 0;
        out->Type = REG_SZ;
        out->DataLength = data_bytes;
        std::memcpy(out->Data, fake_val->c_str(), data_bytes);
        st.audit.record("reg", audit_tag);
        return nt::kStatusSuccess;
    }

    if (KeyValueInformationClass == nt::kKeyValueFullInformation) {
        const ULONG name_bytes = static_cast<ULONG>(val_name.size() * sizeof(wchar_t));
        const ULONG hdr_bytes = static_cast<ULONG>(offsetof(nt::KEY_VALUE_FULL_INFORMATION_T, Name));
        const ULONG data_off = (hdr_bytes + name_bytes + 3u) & ~3u;
        const ULONG needed = data_off + data_bytes;
        if (ResultLength) *ResultLength = needed;
        if (!KeyValueInformation || Length < needed) {
            return nt::kStatusBufferOverflow;
        }
        auto* out = static_cast<nt::KEY_VALUE_FULL_INFORMATION_T*>(KeyValueInformation);
        out->TitleIndex = 0;
        out->Type = REG_SZ;
        out->DataOffset = data_off;
        out->DataLength = data_bytes;
        out->NameLength = name_bytes;
        std::memcpy(out->Name, val_name.data(), name_bytes);
        std::memcpy(static_cast<uint8_t*>(KeyValueInformation) + data_off, fake_val->c_str(), data_bytes);
        st.audit.record("reg", audit_tag);
        return nt::kStatusSuccess;
    }

    return status;
}

namespace {

using FnGetVolumeInformationW = BOOL(WINAPI*)(LPCWSTR, LPWSTR, DWORD, LPDWORD, LPDWORD, LPDWORD, LPWSTR, DWORD);
using FnGetVolumeInformationA = BOOL(WINAPI*)(LPCSTR, LPSTR, DWORD, LPDWORD, LPDWORD, LPDWORD, LPSTR, DWORD);
using FnGetComputerNameW = BOOL(WINAPI*)(LPWSTR, LPDWORD);
using FnGetComputerNameA = BOOL(WINAPI*)(LPSTR, LPDWORD);
using FnGetComputerNameExW = BOOL(WINAPI*)(COMPUTER_NAME_FORMAT, LPWSTR, LPDWORD);
using FnGetComputerNameExA = BOOL(WINAPI*)(COMPUTER_NAME_FORMAT, LPSTR, LPDWORD);

struct FpHookState {
    FnGetVolumeInformationW orig_get_vol_w{nullptr};
    FnGetVolumeInformationA orig_get_vol_a{nullptr};
    FnGetComputerNameW orig_get_comp_w{nullptr};
    FnGetComputerNameA orig_get_comp_a{nullptr};
    FnGetComputerNameExW orig_get_comp_ex_w{nullptr};
    FnGetComputerNameExA orig_get_comp_ex_a{nullptr};
};

FpHookState& fp_state() {
    static FpHookState s;
    return s;
}

bool should_spoof_comp_format(COMPUTER_NAME_FORMAT fmt) {
    return fmt != ComputerNameDnsDomain && fmt != ComputerNamePhysicalDnsDomain;
}

BOOL WINAPI HookedGetVolumeInformationW(
    LPCWSTR lpRootPathName, LPWSTR lpVolumeNameBuffer, DWORD nVolumeNameSize,
    LPDWORD lpVolumeSerialNumber, LPDWORD lpMaximumComponentLength,
    LPDWORD lpFileSystemFlags, LPWSTR lpFileSystemNameBuffer, DWORD nFileSystemNameSize) {
    BOOL ok = fp_state().orig_get_vol_w(
        lpRootPathName, lpVolumeNameBuffer, nVolumeNameSize, lpVolumeSerialNumber,
        lpMaximumComponentLength, lpFileSystemFlags, lpFileSystemNameBuffer, nFileSystemNameSize);
    auto& st = state();
    if (ok && lpVolumeSerialNumber && st.active.load(std::memory_order_acquire) &&
        !ReentrancyGuard::active() && st.filter.has_fake_volume_serial()) {
        ReentrancyGuard guard;
        *lpVolumeSerialNumber = st.filter.fake_volume_serial();
        st.audit.record("fp", L"spoof:VolumeSerial");
    }
    return ok;
}

BOOL WINAPI HookedGetVolumeInformationA(
    LPCSTR lpRootPathName, LPSTR lpVolumeNameBuffer, DWORD nVolumeNameSize,
    LPDWORD lpVolumeSerialNumber, LPDWORD lpMaximumComponentLength,
    LPDWORD lpFileSystemFlags, LPSTR lpFileSystemNameBuffer, DWORD nFileSystemNameSize) {
    BOOL ok = fp_state().orig_get_vol_a(
        lpRootPathName, lpVolumeNameBuffer, nVolumeNameSize, lpVolumeSerialNumber,
        lpMaximumComponentLength, lpFileSystemFlags, lpFileSystemNameBuffer, nFileSystemNameSize);
    auto& st = state();
    if (ok && lpVolumeSerialNumber && st.active.load(std::memory_order_acquire) &&
        !ReentrancyGuard::active() && st.filter.has_fake_volume_serial()) {
        ReentrancyGuard guard;
        *lpVolumeSerialNumber = st.filter.fake_volume_serial();
        st.audit.record("fp", L"spoof:VolumeSerial");
    }
    return ok;
}

BOOL write_fake_comp_w(LPWSTR lpBuffer, LPDWORD nSize, DWORD overflow_err) {
    if (!nSize) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    const auto& fake = state().filter.fake_computer_name();
    DWORD needed = static_cast<DWORD>(fake.size() + 1);
    if (!lpBuffer || *nSize < needed) {
        *nSize = needed;
        SetLastError(overflow_err);
        return FALSE;
    }
    std::memcpy(lpBuffer, fake.c_str(), static_cast<size_t>(needed) * sizeof(wchar_t));
    *nSize = static_cast<DWORD>(fake.size());
    state().audit.record("fp", L"spoof:ComputerName");
    return TRUE;
}

BOOL write_fake_comp_a(LPSTR lpBuffer, LPDWORD nSize, DWORD overflow_err) {
    if (!nSize) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    std::string fake = wide_to_utf8(state().filter.fake_computer_name());
    DWORD needed = static_cast<DWORD>(fake.size() + 1);
    if (!lpBuffer || *nSize < needed) {
        *nSize = needed;
        SetLastError(overflow_err);
        return FALSE;
    }
    std::memcpy(lpBuffer, fake.c_str(), needed);
    *nSize = static_cast<DWORD>(fake.size());
    state().audit.record("fp", L"spoof:ComputerName");
    return TRUE;
}

BOOL WINAPI HookedGetComputerNameW(LPWSTR lpBuffer, LPDWORD nSize) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() &&
        st.filter.has_fake_computer_name()) {
        ReentrancyGuard guard;
        return write_fake_comp_w(lpBuffer, nSize, ERROR_BUFFER_OVERFLOW);
    }
    return fp_state().orig_get_comp_w(lpBuffer, nSize);
}

BOOL WINAPI HookedGetComputerNameA(LPSTR lpBuffer, LPDWORD nSize) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() &&
        st.filter.has_fake_computer_name()) {
        ReentrancyGuard guard;
        return write_fake_comp_a(lpBuffer, nSize, ERROR_BUFFER_OVERFLOW);
    }
    return fp_state().orig_get_comp_a(lpBuffer, nSize);
}

BOOL WINAPI HookedGetComputerNameExW(COMPUTER_NAME_FORMAT NameType, LPWSTR lpBuffer, LPDWORD nSize) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() &&
        st.filter.has_fake_computer_name() && should_spoof_comp_format(NameType)) {
        ReentrancyGuard guard;
        return write_fake_comp_w(lpBuffer, nSize, ERROR_MORE_DATA);
    }
    return fp_state().orig_get_comp_ex_w(NameType, lpBuffer, nSize);
}

BOOL WINAPI HookedGetComputerNameExA(COMPUTER_NAME_FORMAT NameType, LPSTR lpBuffer, LPDWORD nSize) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() &&
        st.filter.has_fake_computer_name() && should_spoof_comp_format(NameType)) {
        ReentrancyGuard guard;
        return write_fake_comp_a(lpBuffer, nSize, ERROR_MORE_DATA);
    }
    return fp_state().orig_get_comp_ex_a(NameType, lpBuffer, nSize);
}

} // namespace

void install_fp_hooks() {
    auto& st = state();
    if (!st.filter.has_fake_volume_serial() && !st.filter.has_fake_computer_name()) return;

    auto& fs = fp_state();
    HMODULE hKb = GetModuleHandleW(L"kernelbase.dll");
    HMODULE hK32 = GetModuleHandleW(L"kernel32.dll");
    auto resolve = [&](const char* name) -> FARPROC {
        FARPROC p = hKb ? GetProcAddress(hKb, name) : nullptr;
        if (!p && hK32) p = GetProcAddress(hK32, name);
        return p;
    };

    if (st.filter.has_fake_volume_serial()) {
        fs.orig_get_vol_w = reinterpret_cast<FnGetVolumeInformationW>(resolve("GetVolumeInformationW"));
        fs.orig_get_vol_a = reinterpret_cast<FnGetVolumeInformationA>(resolve("GetVolumeInformationA"));
    }
    if (st.filter.has_fake_computer_name()) {
        fs.orig_get_comp_w = reinterpret_cast<FnGetComputerNameW>(resolve("GetComputerNameW"));
        fs.orig_get_comp_a = reinterpret_cast<FnGetComputerNameA>(resolve("GetComputerNameA"));
        fs.orig_get_comp_ex_w = reinterpret_cast<FnGetComputerNameExW>(resolve("GetComputerNameExW"));
        fs.orig_get_comp_ex_a = reinterpret_cast<FnGetComputerNameExA>(resolve("GetComputerNameExA"));
    }

    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    if (fs.orig_get_vol_w) DetourAttach(reinterpret_cast<PVOID*>(&fs.orig_get_vol_w), HookedGetVolumeInformationW);
    if (fs.orig_get_vol_a) DetourAttach(reinterpret_cast<PVOID*>(&fs.orig_get_vol_a), HookedGetVolumeInformationA);
    if (fs.orig_get_comp_w) DetourAttach(reinterpret_cast<PVOID*>(&fs.orig_get_comp_w), HookedGetComputerNameW);
    if (fs.orig_get_comp_a) DetourAttach(reinterpret_cast<PVOID*>(&fs.orig_get_comp_a), HookedGetComputerNameA);
    if (fs.orig_get_comp_ex_w) DetourAttach(reinterpret_cast<PVOID*>(&fs.orig_get_comp_ex_w), HookedGetComputerNameExW);
    if (fs.orig_get_comp_ex_a) DetourAttach(reinterpret_cast<PVOID*>(&fs.orig_get_comp_ex_a), HookedGetComputerNameExA);
    DetourTransactionCommit();
}

} // namespace bridle::hook
