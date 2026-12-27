#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "common/nt_defs.hpp"
#include "common/policy.hpp"
#include "hook/audit.hpp"

namespace bridle::hook {

struct HookWatch {
    void* entry{nullptr};
    uint8_t expected[5]{};
};

struct HookState {
    std::atomic<bool> active{false};
    std::atomic<bool> hook_removed_reported{false};
    PolicyData policy;
    FilterEngine filter;
    std::vector<uint8_t> raw_blob;
    std::vector<HookWatch> watches;
    AuditLog audit;

    nt::FnNtCreateFile orig_nt_create_file{nullptr};
    nt::FnNtOpenFile orig_nt_open_file{nullptr};
    nt::FnNtQueryAttributesFile orig_nt_query_attr_file{nullptr};
    nt::FnNtQueryFullAttributesFile orig_nt_query_full_attr_file{nullptr};
    nt::FnNtQueryDirectoryFile orig_nt_query_dir_file{nullptr};
    nt::FnNtQueryDirectoryFileEx orig_nt_query_dir_file_ex{nullptr};
    nt::FnNtQuerySystemInformation orig_nt_query_sys_info{nullptr};
    nt::FnNtCreateKey orig_nt_create_key{nullptr};
    nt::FnNtOpenKey orig_nt_open_key{nullptr};
    nt::FnNtOpenKeyEx orig_nt_open_key_ex{nullptr};
    nt::FnNtEnumerateKey orig_nt_enumerate_key{nullptr};
    nt::FnNtQueryValueKey orig_nt_query_value_key{nullptr};
    nt::FnNtQueryObject nt_query_object{nullptr};
    nt::FnNtQueryKey nt_query_key{nullptr};
    nt::FnCreateProcessInternalW orig_create_process_internal_w{nullptr};
};

HookState& state();

// File system hooks (hook_fs.cpp)
NTSTATUS NTAPI HookedNtCreateFile(
    PHANDLE FileHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes,
    PIO_STATUS_BLOCK IoStatusBlock, PLARGE_INTEGER AllocationSize, ULONG FileAttributes,
    ULONG ShareAccess, ULONG CreateDisposition, ULONG CreateOptions, PVOID EaBuffer, ULONG EaLength);

NTSTATUS NTAPI HookedNtOpenFile(
    PHANDLE FileHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes,
    PIO_STATUS_BLOCK IoStatusBlock, ULONG ShareAccess, ULONG OpenOptions);

NTSTATUS NTAPI HookedNtQueryAttributesFile(
    POBJECT_ATTRIBUTES ObjectAttributes, PVOID FileInformation);

NTSTATUS NTAPI HookedNtQueryFullAttributesFile(
    POBJECT_ATTRIBUTES ObjectAttributes, PVOID FileInformation);

NTSTATUS NTAPI HookedNtQueryDirectoryFile(
    HANDLE FileHandle, HANDLE Event, PIO_APC_ROUTINE ApcRoutine, PVOID ApcContext,
    PIO_STATUS_BLOCK IoStatusBlock, PVOID FileInformation, ULONG Length,
    FILE_INFORMATION_CLASS FileInformationClass, BOOLEAN ReturnSingleEntry,
    PUNICODE_STRING FileName, BOOLEAN RestartScan);

NTSTATUS NTAPI HookedNtQueryDirectoryFileEx(
    HANDLE FileHandle, HANDLE Event, PIO_APC_ROUTINE ApcRoutine, PVOID ApcContext,
    PIO_STATUS_BLOCK IoStatusBlock, PVOID FileInformation, ULONG Length,
    FILE_INFORMATION_CLASS FileInformationClass, ULONG QueryFlags, PUNICODE_STRING FileName);

// Process hooks (hook_proc.cpp)
NTSTATUS NTAPI HookedNtQuerySystemInformation(
    SYSTEM_INFORMATION_CLASS SystemInformationClass, PVOID SystemInformation,
    ULONG SystemInformationLength, PULONG ReturnLength);

BOOL WINAPI HookedCreateProcessInternalW(
    HANDLE hUserToken, LPCWSTR lpApplicationName, LPWSTR lpCommandLine,
    LPSECURITY_ATTRIBUTES lpProcessAttributes, LPSECURITY_ATTRIBUTES lpThreadAttributes,
    BOOL bInheritHandles, DWORD dwCreationFlags, LPVOID lpEnvironment,
    LPCWSTR lpCurrentDirectory, LPSTARTUPINFOW lpStartupInfo,
    LPPROCESS_INFORMATION lpProcessInformation, PHANDLE hNewToken);

// Registry hooks (hook_reg.cpp)
NTSTATUS NTAPI HookedNtCreateKey(
    PHANDLE KeyHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes,
    ULONG TitleIndex, PUNICODE_STRING Class, ULONG CreateOptions, PULONG Disposition);
NTSTATUS NTAPI HookedNtOpenKey(PHANDLE KeyHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes);
NTSTATUS NTAPI HookedNtOpenKeyEx(PHANDLE KeyHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes, ULONG OpenOptions);
NTSTATUS NTAPI HookedNtEnumerateKey(HANDLE KeyHandle, ULONG Index, ULONG KeyInformationClass,
                                    PVOID KeyInformation, ULONG Length, PULONG ResultLength);
NTSTATUS NTAPI HookedNtQueryValueKey(HANDLE KeyHandle, PUNICODE_STRING ValueName, ULONG KeyValueInformationClass,
                                     PVOID KeyValueInformation, ULONG Length, PULONG ResultLength);

// Local network environment & fingerprint hooks (hook_net.cpp / hook_reg.cpp)
void install_net_hooks();
void uninstall_net_hooks();
void install_fp_hooks();

} // namespace bridle::hook
