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

} // namespace bridle::hook
