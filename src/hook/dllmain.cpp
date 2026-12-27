#include <windows.h>
#include <detours.h>

#include <cstring>

#include "common/path_util.hpp"
#include "hook/guard.hpp"
#include "hook/hook_state.hpp"

namespace bridle::hook {

HookState& state() {
    static HookState s;
    return s;
}

namespace {

std::wstring get_self_proc_basename() {
    wchar_t buf[MAX_PATH * 2]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if (n == 0 || n >= std::size(buf)) return L"unknown.exe";
    return to_lower_copy(extract_basename(std::wstring_view(buf, n)));
}

void install_hooks() {
    auto& st = state();
    HMODULE hNt = GetModuleHandleW(L"ntdll.dll");
    if (!hNt) return;

    st.nt_query_object = reinterpret_cast<nt::FnNtQueryObject>(GetProcAddress(hNt, "NtQueryObject"));
    st.nt_query_key = reinterpret_cast<nt::FnNtQueryKey>(GetProcAddress(hNt, "NtQueryKey"));

    const bool want_fs = st.filter.has_fs_rules();
    const bool want_proc = st.filter.has_proc_rules();
    const bool want_reg = st.filter.has_reg_rules();

    if (want_fs) {
        st.orig_nt_create_file = reinterpret_cast<nt::FnNtCreateFile>(GetProcAddress(hNt, "NtCreateFile"));
        st.orig_nt_open_file = reinterpret_cast<nt::FnNtOpenFile>(GetProcAddress(hNt, "NtOpenFile"));
        st.orig_nt_query_attr_file = reinterpret_cast<nt::FnNtQueryAttributesFile>(GetProcAddress(hNt, "NtQueryAttributesFile"));
        st.orig_nt_query_full_attr_file = reinterpret_cast<nt::FnNtQueryFullAttributesFile>(GetProcAddress(hNt, "NtQueryFullAttributesFile"));
        st.orig_nt_query_dir_file = reinterpret_cast<nt::FnNtQueryDirectoryFile>(GetProcAddress(hNt, "NtQueryDirectoryFile"));
        st.orig_nt_query_dir_file_ex = reinterpret_cast<nt::FnNtQueryDirectoryFileEx>(GetProcAddress(hNt, "NtQueryDirectoryFileEx"));
    }
    if (want_proc) {
        st.orig_nt_query_sys_info = reinterpret_cast<nt::FnNtQuerySystemInformation>(GetProcAddress(hNt, "NtQuerySystemInformation"));
    }
    if (want_reg) {
        st.orig_nt_create_key = reinterpret_cast<nt::FnNtCreateKey>(GetProcAddress(hNt, "NtCreateKey"));
        st.orig_nt_open_key = reinterpret_cast<nt::FnNtOpenKey>(GetProcAddress(hNt, "NtOpenKey"));
        st.orig_nt_open_key_ex = reinterpret_cast<nt::FnNtOpenKeyEx>(GetProcAddress(hNt, "NtOpenKeyEx"));
        st.orig_nt_enumerate_key = reinterpret_cast<nt::FnNtEnumerateKey>(GetProcAddress(hNt, "NtEnumerateKey"));
    st.orig_nt_query_value_key = reinterpret_cast<nt::FnNtQueryValueKey>(GetProcAddress(hNt, "NtQueryValueKey"));
    }

    // Always hook CreateProcessInternalW so any process launched by the target inherits the policy.
    HMODULE hKb = GetModuleHandleW(L"kernelbase.dll");
    if (hKb) {
        st.orig_create_process_internal_w = reinterpret_cast<nt::FnCreateProcessInternalW>(
            GetProcAddress(hKb, "CreateProcessInternalW"));
    }
    if (!st.orig_create_process_internal_w) {
        HMODULE hK32 = GetModuleHandleW(L"kernel32.dll");
        if (hK32) {
            st.orig_create_process_internal_w = reinterpret_cast<nt::FnCreateProcessInternalW>(
                GetProcAddress(hK32, "CreateProcessInternalW"));
        }
    }

    std::vector<void*> attached_entries;
    auto attach_and_track = [&](auto& orig_fn, auto hooked_fn) {
        if (!orig_fn) return;
        void* raw_entry = reinterpret_cast<void*>(orig_fn);
        if (DetourAttach(reinterpret_cast<PVOID*>(&orig_fn), hooked_fn) == NO_ERROR) {
            attached_entries.push_back(raw_entry);
        }
    };

    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());

    attach_and_track(st.orig_nt_create_file, HookedNtCreateFile);
    attach_and_track(st.orig_nt_open_file, HookedNtOpenFile);
    attach_and_track(st.orig_nt_query_attr_file, HookedNtQueryAttributesFile);
    attach_and_track(st.orig_nt_query_full_attr_file, HookedNtQueryFullAttributesFile);
    attach_and_track(st.orig_nt_query_dir_file, HookedNtQueryDirectoryFile);
    attach_and_track(st.orig_nt_query_dir_file_ex, HookedNtQueryDirectoryFileEx);
    attach_and_track(st.orig_nt_query_sys_info, HookedNtQuerySystemInformation);
    attach_and_track(st.orig_nt_create_key, HookedNtCreateKey);
    attach_and_track(st.orig_nt_open_key, HookedNtOpenKey);
    attach_and_track(st.orig_nt_open_key_ex, HookedNtOpenKeyEx);
    attach_and_track(st.orig_nt_enumerate_key, HookedNtEnumerateKey);
    attach_and_track(st.orig_nt_query_value_key, HookedNtQueryValueKey);
    attach_and_track(st.orig_create_process_internal_w, HookedCreateProcessInternalW);

    if (DetourTransactionCommit() == NO_ERROR) {
        st.watches.clear();
        st.watches.reserve(attached_entries.size());
        for (void* entry : attached_entries) {
            HookWatch w{};
            w.entry = entry;
            std::memcpy(w.expected, entry, sizeof(w.expected));
            st.watches.push_back(w);
        }
        st.active.store(true, std::memory_order_release);
        install_net_hooks();
        install_fp_hooks();
    }
}

void check_hook_integrity(bool immediate_flush) {
    auto& st = state();
    if (st.hook_removed_reported.load(std::memory_order_acquire) || st.watches.empty()) return;
    for (const auto& w : st.watches) {
        if (w.entry && std::memcmp(w.entry, w.expected, sizeof(w.expected)) != 0) {
            if (!st.hook_removed_reported.exchange(true, std::memory_order_acq_rel)) {
                st.audit.record("warn", L"hook_removed", immediate_flush);
            }
            return;
        }
    }
}

} // namespace
} // namespace bridle::hook

// Exported via bridle_hook.def as unmangled "BridleInit" on both x64 and x86.
// Invoked outside Loader Lock after the launcher detaches.
extern "C" DWORD WINAPI BridleInit(LPVOID param) {
    if (!param) return 1;

    bridle::PolicyBlobHeader hdr{};
    std::memcpy(&hdr, param, sizeof(hdr));
    if (hdr.magic != bridle::kPolicyBlobMagic || hdr.version != bridle::kPolicyBlobVersion ||
        hdr.total_bytes < sizeof(bridle::PolicyBlobHeader) || hdr.total_bytes > 16u * 1024u * 1024u) {
        return 2;
    }

    auto& st = bridle::hook::state();
    if (st.active.load(std::memory_order_acquire)) {
        return 0;
    }

    st.raw_blob.resize(hdr.total_bytes);
    std::memcpy(st.raw_blob.data(), param, hdr.total_bytes);

    if (!bridle::deserialize_policy_blob(st.raw_blob.data(), st.policy)) {
        st.raw_blob.clear();
        return 3;
    }

    st.filter.compile(st.policy);
    st.audit.init(st.policy.rule_label, bridle::hook::get_self_proc_basename(), st.policy.stats_file_path);
    st.audit.set_before_flush_check([]() { bridle::hook::check_hook_integrity(/*immediate_flush=*/false); });

    bridle::hook::ReentrancyGuard guard;
    bridle::hook::install_hooks();
    return st.active.load(std::memory_order_acquire) ? 0 : 4;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID /*reserved*/) {
    if (reason == DLL_PROCESS_ATTACH) {
        // Loader Lock safe: perform zero hooks, zero I/O, zero allocations here.
        DisableThreadLibraryCalls(hModule);
    } else if (reason == DLL_PROCESS_DETACH) {
        auto& st = bridle::hook::state();
        if (st.active.exchange(false, std::memory_order_acq_rel)) {
            bridle::hook::ReentrancyGuard guard;
            bridle::hook::uninstall_net_hooks();
            bridle::hook::check_hook_integrity(/*immediate_flush=*/false);
            st.audit.flush();
        }
    }
    return TRUE;
}
