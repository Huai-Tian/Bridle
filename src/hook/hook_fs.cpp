#include "hook/hook_state.hpp"
#include "hook/guard.hpp"

#include <cstring>
#include <string>

namespace bridle::hook {

namespace {

std::wstring handle_to_dos_path(HANDLE h) {
    if (!h || h == INVALID_HANDLE_VALUE) return {};
    wchar_t buf[MAX_PATH * 4]{};
    DWORD n = GetFinalPathNameByHandleW(h, buf, static_cast<DWORD>(std::size(buf)), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (n == 0 || n >= std::size(buf)) return {};
    return normalize_dos_path(std::wstring_view(buf, n));
}

std::wstring resolve_object_attributes_dos_path(POBJECT_ATTRIBUTES oa) {
    if (!oa || !oa->ObjectName || !oa->ObjectName->Buffer || oa->ObjectName->Length == 0) {
        return {};
    }
    std::wstring_view rel(oa->ObjectName->Buffer, oa->ObjectName->Length / sizeof(wchar_t));
    if (oa->RootDirectory) {
        std::wstring root = handle_to_dos_path(oa->RootDirectory);
        if (root.empty()) return {};
        std::wstring combined = root;
        if (!combined.empty() && combined.back() != L'\\' && !rel.empty() && rel.front() != L'\\') {
            combined.push_back(L'\\');
        }
        combined.append(rel);
        return expand_short_path_best_effort(normalize_dos_path(combined));
    }
    return expand_short_path_best_effort(normalize_dos_path(rel));
}

bool extract_dir_entry_name(ULONG cls, const uint8_t* entry, std::wstring_view& out_name) {
    switch (cls) {
    case nt::kFileDirectoryInformation: {
        const auto* e = reinterpret_cast<const nt::FILE_DIRECTORY_INFORMATION_T*>(entry);
        out_name = std::wstring_view(e->FileName, e->FileNameLength / sizeof(wchar_t));
        return true;
    }
    case nt::kFileFullDirectoryInformation: {
        const auto* e = reinterpret_cast<const nt::FILE_FULL_DIR_INFORMATION_T*>(entry);
        out_name = std::wstring_view(e->FileName, e->FileNameLength / sizeof(wchar_t));
        return true;
    }
    case nt::kFileBothDirectoryInformation: {
        const auto* e = reinterpret_cast<const nt::FILE_BOTH_DIR_INFORMATION_T*>(entry);
        out_name = std::wstring_view(e->FileName, e->FileNameLength / sizeof(wchar_t));
        return true;
    }
    case nt::kFileNamesInformation: {
        const auto* e = reinterpret_cast<const nt::FILE_NAMES_INFORMATION_T*>(entry);
        out_name = std::wstring_view(e->FileName, e->FileNameLength / sizeof(wchar_t));
        return true;
    }
    case nt::kFileIdBothDirectoryInformation: {
        const auto* e = reinterpret_cast<const nt::FILE_ID_BOTH_DIR_INFORMATION_T*>(entry);
        out_name = std::wstring_view(e->FileName, e->FileNameLength / sizeof(wchar_t));
        return true;
    }
    case nt::kFileIdFullDirectoryInformation: {
        const auto* e = reinterpret_cast<const nt::FILE_ID_FULL_DIR_INFORMATION_T*>(entry);
        out_name = std::wstring_view(e->FileName, e->FileNameLength / sizeof(wchar_t));
        return true;
    }
    case nt::kFileIdExtdDirectoryInformation: {
        const auto* e = reinterpret_cast<const nt::FILE_ID_EXTD_DIR_INFORMATION_T*>(entry);
        out_name = std::wstring_view(e->FileName, e->FileNameLength / sizeof(wchar_t));
        return true;
    }
    case nt::kFileIdExtdBothDirectoryInformation: {
        const auto* e = reinterpret_cast<const nt::FILE_ID_EXTD_BOTH_DIR_INFORMATION_T*>(entry);
        out_name = std::wstring_view(e->FileName, e->FileNameLength / sizeof(wchar_t));
        return true;
    }
    default:
        return false;
    }
}

bool filter_directory_buffer(
    HANDLE dir_handle,
    PVOID buffer,
    ULONG buffer_len,
    ULONG info_class,
    PIO_STATUS_BLOCK iosb,
    bool& all_filtered_out) {
    all_filtered_out = false;
    auto& st = state();
    if (!buffer || buffer_len < sizeof(ULONG) || !st.filter.has_fs_rules()) return false;

    std::wstring parent = handle_to_dos_path(dir_handle);
    if (parent.empty()) return false;

    // Fast directory-level pruning: skip entire directory listing when no literal rule can match here
    if (!st.filter.can_dir_contain_hidden(parent)) return false;

    std::wstring prefix = parent;
    if (!prefix.empty() && prefix.back() != L'\\') prefix.push_back(L'\\');

    auto* base = static_cast<uint8_t*>(buffer);
    ULONG cur_off = 0;
    uint8_t* prev = nullptr;
    ULONG prev_off = 0;
    size_t kept = 0;
    size_t hidden_count = 0;
    std::wstring full_buf;
    full_buf.reserve(prefix.size() + 128);

    for (;;) {
        if (cur_off + sizeof(ULONG) > buffer_len) break;
        uint8_t* cur = base + cur_off;
        ULONG next_rel = 0;
        std::memcpy(&next_rel, cur, sizeof(ULONG));

        std::wstring_view fname;
        if (!extract_dir_entry_name(info_class, cur, fname)) {
            return false;
        }

        bool hide = false;
        if (fname != L"." && fname != L"..") {
            full_buf.assign(prefix);
            full_buf.append(fname);
            std::wstring full = to_lower_copy(full_buf);
            if (st.filter.is_path_hidden(full)) {
                hide = true;
                ++hidden_count;
                st.audit.record("fs", full);
            }
        }

        if (hide) {
            if (next_rel == 0) {
                if (prev) {
                    ULONG zero = 0;
                    std::memcpy(prev, &zero, sizeof(ULONG));
                }
                break;
            }
            ULONG next_abs = cur_off + next_rel;
            if (next_abs >= buffer_len) break;

            if (!prev) {
                ULONG remaining = buffer_len - next_abs;
                std::memmove(base, base + next_abs, remaining);
                buffer_len -= next_abs;
                if (iosb && iosb->Information > next_abs) {
                    iosb->Information -= next_abs;
                }
                cur_off = 0;
                continue;
            } else {
                ULONG new_delta = next_abs - prev_off;
                std::memcpy(prev, &new_delta, sizeof(ULONG));
                cur_off = next_abs;
                continue;
            }
        }

        ++kept;
        if (next_rel == 0) break;
        prev = cur;
        prev_off = cur_off;
        cur_off += next_rel;
    }

    if (hidden_count > 0 && kept == 0) {
        all_filtered_out = true;
        if (iosb) iosb->Information = 0;
    }
    return hidden_count > 0;
}

} // namespace

NTSTATUS NTAPI HookedNtCreateFile(
    PHANDLE FileHandle,
    ACCESS_MASK DesiredAccess,
    POBJECT_ATTRIBUTES ObjectAttributes,
    PIO_STATUS_BLOCK IoStatusBlock,
    PLARGE_INTEGER AllocationSize,
    ULONG FileAttributes,
    ULONG ShareAccess,
    ULONG CreateDisposition,
    ULONG CreateOptions,
    PVOID EaBuffer,
    ULONG EaLength) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() && st.filter.has_fs_rules()) {
        ReentrancyGuard guard;
        std::wstring path = resolve_object_attributes_dos_path(ObjectAttributes);
        if (!path.empty() && st.filter.is_path_hidden(path)) {
            st.audit.record("fs", path);
            if (IoStatusBlock) {
                IoStatusBlock->Status = nt::kStatusObjectNameNotFound;
                IoStatusBlock->Information = 0;
            }
            return nt::kStatusObjectNameNotFound;
        }
    }
    return st.orig_nt_create_file(
        FileHandle, DesiredAccess, ObjectAttributes, IoStatusBlock, AllocationSize,
        FileAttributes, ShareAccess, CreateDisposition, CreateOptions, EaBuffer, EaLength);
}

NTSTATUS NTAPI HookedNtOpenFile(
    PHANDLE FileHandle,
    ACCESS_MASK DesiredAccess,
    POBJECT_ATTRIBUTES ObjectAttributes,
    PIO_STATUS_BLOCK IoStatusBlock,
    ULONG ShareAccess,
    ULONG OpenOptions) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() && st.filter.has_fs_rules()) {
        ReentrancyGuard guard;
        std::wstring path = resolve_object_attributes_dos_path(ObjectAttributes);
        if (!path.empty() && st.filter.is_path_hidden(path)) {
            st.audit.record("fs", path);
            if (IoStatusBlock) {
                IoStatusBlock->Status = nt::kStatusObjectNameNotFound;
                IoStatusBlock->Information = 0;
            }
            return nt::kStatusObjectNameNotFound;
        }
    }
    return st.orig_nt_open_file(FileHandle, DesiredAccess, ObjectAttributes, IoStatusBlock, ShareAccess, OpenOptions);
}

NTSTATUS NTAPI HookedNtQueryAttributesFile(
    POBJECT_ATTRIBUTES ObjectAttributes,
    PVOID FileInformation) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() && st.filter.has_fs_rules()) {
        ReentrancyGuard guard;
        std::wstring path = resolve_object_attributes_dos_path(ObjectAttributes);
        if (!path.empty() && st.filter.is_path_hidden(path)) {
            st.audit.record("fs", path);
            return nt::kStatusObjectNameNotFound;
        }
    }
    return st.orig_nt_query_attr_file(ObjectAttributes, FileInformation);
}

NTSTATUS NTAPI HookedNtQueryFullAttributesFile(
    POBJECT_ATTRIBUTES ObjectAttributes,
    PVOID FileInformation) {
    auto& st = state();
    if (st.active.load(std::memory_order_acquire) && !ReentrancyGuard::active() && st.filter.has_fs_rules()) {
        ReentrancyGuard guard;
        std::wstring path = resolve_object_attributes_dos_path(ObjectAttributes);
        if (!path.empty() && st.filter.is_path_hidden(path)) {
            st.audit.record("fs", path);
            return nt::kStatusObjectNameNotFound;
        }
    }
    return st.orig_nt_query_full_attr_file(ObjectAttributes, FileInformation);
}

NTSTATUS NTAPI HookedNtQueryDirectoryFile(
    HANDLE FileHandle,
    HANDLE Event,
    PIO_APC_ROUTINE ApcRoutine,
    PVOID ApcContext,
    PIO_STATUS_BLOCK IoStatusBlock,
    PVOID FileInformation,
    ULONG Length,
    FILE_INFORMATION_CLASS FileInformationClass,
    BOOLEAN ReturnSingleEntry,
    PUNICODE_STRING FileName,
    BOOLEAN RestartScan) {
    auto& st = state();
    if (!st.active.load(std::memory_order_acquire) || ReentrancyGuard::active() || !st.filter.has_fs_rules()) {
        return st.orig_nt_query_dir_file(
            FileHandle, Event, ApcRoutine, ApcContext, IoStatusBlock, FileInformation,
            Length, FileInformationClass, ReturnSingleEntry, FileName, RestartScan);
    }

    ReentrancyGuard guard;
    BOOLEAN restart = RestartScan;
    for (;;) {
        NTSTATUS status = st.orig_nt_query_dir_file(
            FileHandle, Event, ApcRoutine, ApcContext, IoStatusBlock, FileInformation,
            Length, FileInformationClass, ReturnSingleEntry, FileName, restart);
        restart = FALSE;
        if (!NT_SUCCESS(status)) return status;

        bool all_filtered = false;
        filter_directory_buffer(
            FileHandle, FileInformation, Length,
            static_cast<ULONG>(FileInformationClass), IoStatusBlock, all_filtered);
        if (!all_filtered) return status;
    }
}

NTSTATUS NTAPI HookedNtQueryDirectoryFileEx(
    HANDLE FileHandle,
    HANDLE Event,
    PIO_APC_ROUTINE ApcRoutine,
    PVOID ApcContext,
    PIO_STATUS_BLOCK IoStatusBlock,
    PVOID FileInformation,
    ULONG Length,
    FILE_INFORMATION_CLASS FileInformationClass,
    ULONG QueryFlags,
    PUNICODE_STRING FileName) {
    auto& st = state();
    if (!st.active.load(std::memory_order_acquire) || ReentrancyGuard::active() || !st.filter.has_fs_rules()) {
        return st.orig_nt_query_dir_file_ex(
            FileHandle, Event, ApcRoutine, ApcContext, IoStatusBlock, FileInformation,
            Length, FileInformationClass, QueryFlags, FileName);
    }

    ReentrancyGuard guard;
    ULONG flags = QueryFlags;
    constexpr ULONG kSlRestartScan = 0x00000001UL;
    for (;;) {
        NTSTATUS status = st.orig_nt_query_dir_file_ex(
            FileHandle, Event, ApcRoutine, ApcContext, IoStatusBlock, FileInformation,
            Length, FileInformationClass, flags, FileName);
        flags &= ~kSlRestartScan;
        if (!NT_SUCCESS(status)) return status;

        bool all_filtered = false;
        filter_directory_buffer(
            FileHandle, FileInformation, Length,
            static_cast<ULONG>(FileInformationClass), IoStatusBlock, all_filtered);
        if (!all_filtered) return status;
    }
}

} // namespace bridle::hook
