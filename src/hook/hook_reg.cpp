#include "hook/hook_state.hpp"
#include "hook/guard.hpp"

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
        !st.filter.has_fake_machine_guid() || !ValueName || !ValueName->Buffer) {
        return status;
    }

    std::wstring_view val_name(ValueName->Buffer, ValueName->Length / sizeof(wchar_t));
    if (val_name.size() != 11 || to_lower_copy(val_name) != L"machineguid") {
        return status;
    }

    if (!NT_SUCCESS(status) && status != nt::kStatusBufferOverflow && status != nt::kStatusInfoLengthMismatch) {
        return status;
    }

    ReentrancyGuard guard;
    std::wstring key_path = query_key_handle_path(KeyHandle);
    if (key_path != L"\\registry\\machine\\software\\microsoft\\cryptography" &&
        key_path != L"\\registry\\machine\\software\\wow6432node\\microsoft\\cryptography") {
        return status;
    }

    const std::wstring& fake_guid = st.filter.fake_machine_guid();
    const ULONG data_bytes = static_cast<ULONG>((fake_guid.size() + 1) * sizeof(wchar_t));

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
        std::memcpy(out->Data, fake_guid.c_str(), data_bytes);
        st.audit.record("reg", L"spoof:MachineGuid");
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
        std::memcpy(static_cast<uint8_t*>(KeyValueInformation) + data_off, fake_guid.c_str(), data_bytes);
        st.audit.record("reg", L"spoof:MachineGuid");
        return nt::kStatusSuccess;
    }

    return status;
}

} // namespace bridle::hook
