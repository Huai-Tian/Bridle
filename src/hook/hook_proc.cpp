#include "hook/hook_state.hpp"
#include "hook/guard.hpp"
#include "common/inject.hpp"
#include "common/path_util.hpp"

#include <cstring>
#include <string>

namespace bridle::hook {

namespace {

std::wstring query_process_image_path(HANDLE hProcess) {
    wchar_t buf[MAX_PATH * 4]{};
    DWORD sz = static_cast<DWORD>(std::size(buf));
    if (QueryFullProcessImageNameW(hProcess, 0, buf, &sz) && sz > 0) {
        return normalize_dos_path(std::wstring_view(buf, sz));
    }
    return {};
}

#if defined(_M_IX86)
// Best-effort extraction of target executable path before CreateProcessInternalW runs.
std::wstring guess_target_exe_path(LPCWSTR app_name, LPCWSTR cmd_line) {
    std::wstring candidate;
    if (app_name && app_name[0] != L'\0') {
        candidate = app_name;
    } else if (cmd_line && cmd_line[0] != L'\0') {
        const wchar_t* p = cmd_line;
        while (*p == L' ' || *p == L'\t') ++p;
        if (*p == L'"') {
            ++p;
            const wchar_t* end = p;
            while (*end && *end != L'"') ++end;
            candidate.assign(p, end);
        } else {
            const wchar_t* end = p;
            while (*end && *end != L' ' && *end != L'\t') ++end;
            candidate.assign(p, end);
        }
    }
    if (candidate.empty()) return {};
    DWORD attrs = GetFileAttributesW(candidate.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        return candidate;
    }
    wchar_t found[MAX_PATH * 2]{};
    DWORD n = SearchPathW(nullptr, candidate.c_str(), L".exe", static_cast<DWORD>(std::size(found)), found, nullptr);
    if (n > 0 && n < std::size(found)) {
        return std::wstring(found, n);
    }
    return candidate;
}

// Delegate x86 -> x64 child injection to 64-bit bridle.exe via named shared-memory section.
void delegate_x64_child_to_bridle(
    const HookState& st,
    DWORD child_pid,
    DWORD child_tid,
    bool keep_suspended) {
    if (st.policy.bridle_exe_path.empty() || st.raw_blob.empty()) return;

    std::wstring shm_name = L"Local\\BridleBlob_" + std::to_wstring(GetCurrentProcessId()) +
                            L"_" + std::to_wstring(child_pid) + L"_" + std::to_wstring(GetTickCount());
    HANDLE hMap = CreateFileMappingW(
        INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
        0, static_cast<DWORD>(st.raw_blob.size()), shm_name.c_str());
    if (!hMap) return;

    void* view = MapViewOfFile(hMap, FILE_MAP_WRITE, 0, 0, st.raw_blob.size());
    if (!view) {
        CloseHandle(hMap);
        return;
    }
    std::memcpy(view, st.raw_blob.data(), st.raw_blob.size());
    UnmapViewOfFile(view);

    std::wstring cmd = L"\"" + st.policy.bridle_exe_path + L"\" --inject-child " +
                       std::to_wstring(child_pid) + L" " +
                       std::to_wstring(child_tid) + L" " +
                       shm_name + L" " +
                       (keep_suspended ? L"1" : L"0");
    std::vector<wchar_t> cmd_mut(cmd.begin(), cmd.end());
    cmd_mut.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(st.policy.bridle_exe_path.c_str(), cmd_mut.data(), nullptr, nullptr,
                       FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 15000);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    CloseHandle(hMap);
}
#endif

} // namespace

NTSTATUS NTAPI HookedNtQuerySystemInformation(
    SYSTEM_INFORMATION_CLASS SystemInformationClass,
    PVOID SystemInformation,
    ULONG SystemInformationLength,
    PULONG ReturnLength) {
    auto& st = state();
    NTSTATUS status = st.orig_nt_query_sys_info(
        SystemInformationClass, SystemInformation, SystemInformationLength, ReturnLength);

    if (!NT_SUCCESS(status) || !SystemInformation ||
        !st.active.load(std::memory_order_acquire) || ReentrancyGuard::active() ||
        !st.filter.has_proc_rules()) {
        return status;
    }

    ULONG cls = static_cast<ULONG>(SystemInformationClass);
    const bool is_basic = (cls == nt::kSystemBasicProcessInformation);
    const bool is_full = (cls == nt::kSystemProcessInformation ||
                          cls == nt::kSystemExtendedProcessInformation ||
                          cls == nt::kSystemFullProcessInformation);
    if (!is_basic && !is_full) {
        return status;
    }

    ReentrancyGuard guard;
    DWORD self_pid = GetCurrentProcessId();
    auto* base = static_cast<uint8_t*>(SystemInformation);
    ULONG cur_off = 0;
    uint8_t* prev = nullptr;
    ULONG prev_off = 0;

    for (;;) {
        ULONG next_rel = 0;
        DWORD pid = 0;
        std::wstring_view img;

        if (is_basic) {
            if (cur_off + sizeof(nt::SYSTEM_BASICPROCESS_INFORMATION_T) > SystemInformationLength) break;
            auto* cur = reinterpret_cast<nt::SYSTEM_BASICPROCESS_INFORMATION_T*>(base + cur_off);
            next_rel = cur->NextEntryOffset;
            pid = static_cast<DWORD>(reinterpret_cast<uintptr_t>(cur->UniqueProcessId));
            if (cur->ImageName.Buffer && cur->ImageName.Length > 0) {
                img = std::wstring_view(cur->ImageName.Buffer, cur->ImageName.Length / sizeof(wchar_t));
            }
        } else {
            if (cur_off + sizeof(SYSTEM_PROCESS_INFORMATION) > SystemInformationLength) break;
            auto* cur = reinterpret_cast<SYSTEM_PROCESS_INFORMATION*>(base + cur_off);
            next_rel = cur->NextEntryOffset;
            pid = static_cast<DWORD>(reinterpret_cast<uintptr_t>(cur->UniqueProcessId));
            if (cur->ImageName.Buffer && cur->ImageName.Length > 0) {
                img = std::wstring_view(cur->ImageName.Buffer, cur->ImageName.Length / sizeof(wchar_t));
            }
        }

        bool hide = false;
        if (pid != 0 && pid != self_pid && !img.empty()) {
            if (st.filter.is_process_hidden(img)) {
                hide = true;
                st.audit.record("proc", to_lower_copy(img));
            }
        }

        if (hide && prev) {
            ULONG new_off = (next_rel == 0) ? 0 : (cur_off + next_rel - prev_off);
            std::memcpy(prev, &new_off, sizeof(ULONG));
            if (next_rel == 0) break;
            cur_off += next_rel;
            continue;
        }

        if (next_rel == 0) break;
        prev = base + cur_off;
        prev_off = cur_off;
        cur_off += next_rel;
    }

    return status;
}

BOOL WINAPI HookedCreateProcessInternalW(
    HANDLE hUserToken,
    LPCWSTR lpApplicationName,
    LPWSTR lpCommandLine,
    LPSECURITY_ATTRIBUTES lpProcessAttributes,
    LPSECURITY_ATTRIBUTES lpThreadAttributes,
    BOOL bInheritHandles,
    DWORD dwCreationFlags,
    LPVOID lpEnvironment,
    LPCWSTR lpCurrentDirectory,
    LPSTARTUPINFOW lpStartupInfo,
    LPPROCESS_INFORMATION lpProcessInformation,
    PHANDLE hNewToken) {
    auto& st = state();
    if (!st.active.load(std::memory_order_acquire) || ReentrancyGuard::active() ||
        st.raw_blob.empty() ||
        (dwCreationFlags & (DEBUG_PROCESS | DEBUG_ONLY_THIS_PROCESS)) != 0) {
        return st.orig_create_process_internal_w(
            hUserToken, lpApplicationName, lpCommandLine, lpProcessAttributes, lpThreadAttributes,
            bInheritHandles, dwCreationFlags, lpEnvironment, lpCurrentDirectory,
            lpStartupInfo, lpProcessInformation, hNewToken);
    }

    ReentrancyGuard guard;
    const bool orig_suspended = (dwCreationFlags & CREATE_SUSPENDED) != 0;
    PROCESS_INFORMATION local_pi{};
    LPPROCESS_INFORMATION pi_ptr = lpProcessInformation ? lpProcessInformation : &local_pi;

#if defined(_M_AMD64)
    // x64 host can debug & inject BOTH x64 and x86 (WOW64) spawned processes directly in-process.
    DWORD child_flags = (dwCreationFlags & ~CREATE_SUSPENDED) | DEBUG_ONLY_THIS_PROCESS;
    BOOL ok = st.orig_create_process_internal_w(
        hUserToken, lpApplicationName, lpCommandLine, lpProcessAttributes, lpThreadAttributes,
        bInheritHandles, child_flags, lpEnvironment, lpCurrentDirectory,
        lpStartupInfo, pi_ptr, hNewToken);
    if (!ok) return FALSE;

    // Never inject bridle.exe itself.
    std::wstring child_img = query_process_image_path(pi_ptr->hProcess);
    bool is_bridle = !st.policy.bridle_exe_path.empty() &&
                     child_img == normalize_dos_path(st.policy.bridle_exe_path);

    inject::inject_debugged_process(
        pi_ptr->hProcess,
        pi_ptr->hThread,
        pi_ptr->dwProcessId,
        st.policy.hook64_dll_path,
        st.policy.hook32_dll_path,
        st.raw_blob,
        /*do_inject=*/!is_bridle,
        /*keep_suspended=*/orig_suspended);

    if (!lpProcessInformation) {
        CloseHandle(local_pi.hThread);
        CloseHandle(local_pi.hProcess);
    }
    return TRUE;
#else
    // x86 (32-bit) host:
    // - If target PE is confirmed x86: use DEBUG_ONLY_THIS_PROCESS (bypasses IFEO + direct in-process inject).
    // - If target PE is x64 (or unresolvable): create CREATE_SUSPENDED and delegate x64 child to bridle.exe.
    std::wstring guessed = guess_target_exe_path(lpApplicationName, lpCommandLine);
    PeInfo pe = guessed.empty() ? PeInfo{} : inspect_pe_file(guessed);

    if (pe.valid && pe.arch == PeArch::X86) {
        DWORD child_flags = (dwCreationFlags & ~CREATE_SUSPENDED) | DEBUG_ONLY_THIS_PROCESS;
        BOOL ok = st.orig_create_process_internal_w(
            hUserToken, lpApplicationName, lpCommandLine, lpProcessAttributes, lpThreadAttributes,
            bInheritHandles, child_flags, lpEnvironment, lpCurrentDirectory,
            lpStartupInfo, pi_ptr, hNewToken);
        if (!ok) return FALSE;

        inject::inject_debugged_process(
            pi_ptr->hProcess,
            pi_ptr->hThread,
            pi_ptr->dwProcessId,
            st.policy.hook64_dll_path,
            st.policy.hook32_dll_path,
            st.raw_blob,
            /*do_inject=*/true,
            /*keep_suspended=*/orig_suspended);

        if (!lpProcessInformation) {
            CloseHandle(local_pi.hThread);
            CloseHandle(local_pi.hProcess);
        }
        return TRUE;
    }

    DWORD child_flags = dwCreationFlags | CREATE_SUSPENDED;
    BOOL ok = st.orig_create_process_internal_w(
        hUserToken, lpApplicationName, lpCommandLine, lpProcessAttributes, lpThreadAttributes,
        bInheritHandles, child_flags, lpEnvironment, lpCurrentDirectory,
        lpStartupInfo, pi_ptr, hNewToken);
    if (!ok) return FALSE;

    std::wstring child_img = query_process_image_path(pi_ptr->hProcess);
    bool is_bridle = !st.policy.bridle_exe_path.empty() &&
                     child_img == normalize_dos_path(st.policy.bridle_exe_path);

    if (is_bridle) {
        // IFEO already redirected this launch to bridle.exe — let it run untouched.
        if (!orig_suspended) ResumeThread(pi_ptr->hThread);
    } else if (inject::detect_process_arch(pi_ptr->hProcess) == PeArch::X64) {
        delegate_x64_child_to_bridle(st, pi_ptr->dwProcessId, pi_ptr->dwThreadId, orig_suspended);
    } else {
        inject::inject_suspended_same_arch_child(
            pi_ptr->dwProcessId,
            pi_ptr->dwThreadId,
            st.policy.hook32_dll_path,
            st.raw_blob,
            orig_suspended);
    }

    if (!lpProcessInformation) {
        CloseHandle(local_pi.hThread);
        CloseHandle(local_pi.hProcess);
    }
    return TRUE;
#endif
}

} // namespace bridle::hook
