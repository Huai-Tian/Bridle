#pragma once

#include <windows.h>
#include <psapi.h>
#include <cstdint>
#include <string>
#include <vector>

#include "common/path_util.hpp"

namespace bridle::inject {

constexpr DWORD kStatusWx86Breakpoint = 0x4000001Fu;

// Build a Unicode environment block matching the current process plus _NO_DEBUG_HEAP=1.
inline std::vector<wchar_t> build_no_debug_heap_env() {
    std::vector<wchar_t> result;
    LPWCH raw = GetEnvironmentStringsW();
    if (!raw) return result;

    bool has_var = false;
    const wchar_t* cur = raw;
    while (*cur != L'\0') {
        std::wstring entry(cur);
        cur += entry.size() + 1;
        if (starts_with_ci(entry, L"_NO_DEBUG_HEAP=")) {
            has_var = true;
        }
        result.insert(result.end(), entry.begin(), entry.end());
        result.push_back(L'\0');
    }
    FreeEnvironmentStringsW(raw);

    if (!has_var) {
        static constexpr wchar_t kVar[] = L"_NO_DEBUG_HEAP=1";
        result.insert(result.end(), kVar, kVar + std::size(kVar));
    }
    result.push_back(L'\0');
    return result;
}

inline bool write_memory_and_flush(HANDLE hProcess, void* addr, const void* data, size_t len) {
    DWORD old_prot = 0;
    if (!VirtualProtectEx(hProcess, addr, len, PAGE_EXECUTE_READWRITE, &old_prot)) {
        return false;
    }
    SIZE_T written = 0;
    BOOL ok = WriteProcessMemory(hProcess, addr, data, len, &written) && written == len;
    DWORD dummy = 0;
    VirtualProtectEx(hProcess, addr, len, old_prot, &dummy);
    FlushInstructionCache(hProcess, addr, len);
    return ok != FALSE;
}

// Determine whether a live process handle is x64 or x86 (WOW64).
inline PeArch detect_process_arch(HANDLE hProcess) {
#if defined(_M_AMD64)
    BOOL is_wow64 = FALSE;
    if (IsWow64Process(hProcess, &is_wow64)) {
        return is_wow64 ? PeArch::X86 : PeArch::X64;
    }
    return PeArch::X64;
#elif defined(_M_IX86)
    BOOL self_wow64 = FALSE;
    IsWow64Process(GetCurrentProcess(), &self_wow64);
    if (!self_wow64) {
        return PeArch::X86;
    }
    BOOL child_wow64 = FALSE;
    if (IsWow64Process(hProcess, &child_wow64)) {
        return child_wow64 ? PeArch::X86 : PeArch::X64;
    }
    return PeArch::X86;
#else
    return PeArch::Unknown;
#endif
}

inline bool find_remote_module_base(HANDLE hProcess, const std::wstring& dll_basename_lower,
                                    DWORD filter_flag, uintptr_t& out_base) {
    out_base = 0;
    HMODULE mods[1024]{};
    DWORD needed = 0;
    if (!EnumProcessModulesEx(hProcess, mods, sizeof(mods), &needed, filter_flag)) {
        return false;
    }
    DWORD count = needed / sizeof(HMODULE);
    if (count > std::size(mods)) count = static_cast<DWORD>(std::size(mods));
    for (DWORD i = 0; i < count; ++i) {
        wchar_t name[MAX_PATH * 2]{};
        if (GetModuleBaseNameW(hProcess, mods[i], name, static_cast<DWORD>(std::size(name))) > 0) {
            if (to_lower_copy(name) == dll_basename_lower) {
                out_base = reinterpret_cast<uintptr_t>(mods[i]);
                return true;
            }
        }
    }
    return false;
}

// Same-architecture LoadLibraryW + BridleInit(blob) after debugger detach & Loader Lock release.
inline bool inject_same_arch_loaded(
    HANDLE hProcess,
    const std::wstring& dll_path,
    const std::vector<uint8_t>& blob,
    std::wstring* err_out = nullptr) {

    const size_t path_bytes = (dll_path.size() + 1) * sizeof(wchar_t);
    void* remote_path = VirtualAllocEx(hProcess, nullptr, path_bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote_path) {
        if (err_out) *err_out = L"VirtualAllocEx failed for DLL path";
        return false;
    }
    SIZE_T written = 0;
    if (!WriteProcessMemory(hProcess, remote_path, dll_path.c_str(), path_bytes, &written) || written != path_bytes) {
        VirtualFreeEx(hProcess, remote_path, 0, MEM_RELEASE);
        if (err_out) *err_out = L"WriteProcessMemory failed for DLL path";
        return false;
    }

    HMODULE hK32 = GetModuleHandleW(L"kernel32.dll");
    auto pLoadLib = reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(hK32, "LoadLibraryW"));
    HANDLE hLoad = CreateRemoteThread(hProcess, nullptr, 0, pLoadLib, remote_path, 0, nullptr);
    if (!hLoad) {
        VirtualFreeEx(hProcess, remote_path, 0, MEM_RELEASE);
        if (err_out) *err_out = L"CreateRemoteThread(LoadLibraryW) failed";
        return false;
    }
    DWORD wait_rc = WaitForSingleObject(hLoad, 15000);
    CloseHandle(hLoad);
    VirtualFreeEx(hProcess, remote_path, 0, MEM_RELEASE);
    if (wait_rc != WAIT_OBJECT_0) {
        if (err_out) *err_out = L"LoadLibraryW remote thread timed out";
        return false;
    }

    uintptr_t remote_base = 0;
    std::wstring base_name = to_lower_copy(extract_basename(dll_path));
#if defined(_M_AMD64)
    DWORD list_flag = LIST_MODULES_64BIT;
#else
    DWORD list_flag = LIST_MODULES_32BIT;
#endif
    if (!find_remote_module_base(hProcess, base_name, list_flag, remote_base) || remote_base == 0) {
        if (err_out) *err_out = L"Injected DLL module not found in target process";
        return false;
    }

    uint32_t init_rva = 0;
    if (!read_pe_export_rva(dll_path, "BridleInit", init_rva) || init_rva == 0) {
        if (err_out) *err_out = L"BridleInit export not found in " + dll_path;
        return false;
    }

    void* remote_blob = VirtualAllocEx(hProcess, nullptr, blob.size(), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote_blob) {
        if (err_out) *err_out = L"VirtualAllocEx failed for policy blob";
        return false;
    }
    if (!WriteProcessMemory(hProcess, remote_blob, blob.data(), blob.size(), &written) || written != blob.size()) {
        VirtualFreeEx(hProcess, remote_blob, 0, MEM_RELEASE);
        if (err_out) *err_out = L"WriteProcessMemory failed for policy blob";
        return false;
    }

    auto remote_init = reinterpret_cast<LPTHREAD_START_ROUTINE>(remote_base + init_rva);
    HANDLE hInit = CreateRemoteThread(hProcess, nullptr, 0, remote_init, remote_blob, 0, nullptr);
    if (!hInit) {
        VirtualFreeEx(hProcess, remote_blob, 0, MEM_RELEASE);
        if (err_out) *err_out = L"CreateRemoteThread(BridleInit) failed";
        return false;
    }
    wait_rc = WaitForSingleObject(hInit, 15000);
    CloseHandle(hInit);
    VirtualFreeEx(hProcess, remote_blob, 0, MEM_RELEASE);
    if (wait_rc != WAIT_OBJECT_0) {
        if (err_out) *err_out = L"BridleInit remote thread timed out";
        return false;
    }
    return true;
}

#if defined(_M_AMD64)
// Inject 32-bit bridle_hook32.dll from an x64 host into a WOW64 (x86) target process.
inline bool inject_wow64_from_x64_loaded(
    HANDLE hProcess,
    const std::wstring& hook32_dll_path,
    const std::vector<uint8_t>& blob,
    std::wstring* err_out = nullptr) {

    // 1. Locate 32-bit SysWOW64\kernel32.dll base inside the WOW64 target
    uintptr_t k32_32_base = 0;
    if (!find_remote_module_base(hProcess, L"kernel32.dll", LIST_MODULES_32BIT, k32_32_base) || k32_32_base == 0) {
        if (err_out) *err_out = L"32-bit kernel32.dll not found in WOW64 target";
        return false;
    }

    wchar_t syswow_dir[MAX_PATH]{};
    UINT n = GetSystemWow64DirectoryW(syswow_dir, static_cast<UINT>(std::size(syswow_dir)));
    if (n == 0 || n >= std::size(syswow_dir)) {
        if (err_out) *err_out = L"GetSystemWow64DirectoryW failed";
        return false;
    }
    std::wstring k32_32_path = std::wstring(syswow_dir) + L"\\kernel32.dll";
    uint32_t loadlib_rva = 0;
    if (!read_pe_export_rva(k32_32_path, "LoadLibraryW", loadlib_rva) || loadlib_rva == 0) {
        if (err_out) *err_out = L"Failed to resolve 32-bit kernel32!LoadLibraryW RVA";
        return false;
    }

    // 2. Write 32-bit DLL path into WOW64 target (automatically allocated below 4GB)
    const size_t path_bytes = (hook32_dll_path.size() + 1) * sizeof(wchar_t);
    void* remote_path = VirtualAllocEx(hProcess, nullptr, path_bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote_path) {
        if (err_out) *err_out = L"VirtualAllocEx failed for 32-bit DLL path";
        return false;
    }
    SIZE_T written = 0;
    if (!WriteProcessMemory(hProcess, remote_path, hook32_dll_path.c_str(), path_bytes, &written) ||
        written != path_bytes) {
        VirtualFreeEx(hProcess, remote_path, 0, MEM_RELEASE);
        if (err_out) *err_out = L"WriteProcessMemory failed for 32-bit DLL path";
        return false;
    }

    auto remote_loadlib32 = reinterpret_cast<LPTHREAD_START_ROUTINE>(k32_32_base + loadlib_rva);
    HANDLE hLoad = CreateRemoteThread(hProcess, nullptr, 0, remote_loadlib32, remote_path, 0, nullptr);
    if (!hLoad) {
        VirtualFreeEx(hProcess, remote_path, 0, MEM_RELEASE);
        if (err_out) *err_out = L"CreateRemoteThread(32-bit LoadLibraryW) failed";
        return false;
    }
    DWORD wait_rc = WaitForSingleObject(hLoad, 15000);
    DWORD hmod32 = 0;
    GetExitCodeThread(hLoad, &hmod32);
    CloseHandle(hLoad);
    VirtualFreeEx(hProcess, remote_path, 0, MEM_RELEASE);
    if (wait_rc != WAIT_OBJECT_0 || hmod32 == 0) {
        if (err_out) *err_out = L"32-bit LoadLibraryW failed or timed out";
        return false;
    }

    // 3. Resolve BridleInit RVA from bridle_hook32.dll PE32 export table and invoke it
    uint32_t init_rva = 0;
    if (!read_pe_export_rva(hook32_dll_path, "BridleInit", init_rva) || init_rva == 0) {
        if (err_out) *err_out = L"BridleInit export not found in " + hook32_dll_path;
        return false;
    }

    void* remote_blob = VirtualAllocEx(hProcess, nullptr, blob.size(), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote_blob) {
        if (err_out) *err_out = L"VirtualAllocEx failed for 32-bit policy blob";
        return false;
    }
    if (!WriteProcessMemory(hProcess, remote_blob, blob.data(), blob.size(), &written) || written != blob.size()) {
        VirtualFreeEx(hProcess, remote_blob, 0, MEM_RELEASE);
        if (err_out) *err_out = L"WriteProcessMemory failed for 32-bit policy blob";
        return false;
    }

    auto remote_init32 = reinterpret_cast<LPTHREAD_START_ROUTINE>(static_cast<uintptr_t>(hmod32) + init_rva);
    HANDLE hInit = CreateRemoteThread(hProcess, nullptr, 0, remote_init32, remote_blob, 0, nullptr);
    if (!hInit) {
        VirtualFreeEx(hProcess, remote_blob, 0, MEM_RELEASE);
        if (err_out) *err_out = L"CreateRemoteThread(32-bit BridleInit) failed";
        return false;
    }
    wait_rc = WaitForSingleObject(hInit, 15000);
    CloseHandle(hInit);
    VirtualFreeEx(hProcess, remote_blob, 0, MEM_RELEASE);
    if (wait_rc != WAIT_OBJECT_0) {
        if (err_out) *err_out = L"32-bit BridleInit remote thread timed out";
        return false;
    }
    return true;
}
#endif

// Drive a freshly created DEBUG_ONLY_THIS_PROCESS target to its OEP (after Loader Lock release),
// detach debugger cleanly, inject the matching x64 or x86 hook DLL + policy blob, and resume.
inline bool inject_debugged_process(
    HANDLE hProcess,
    HANDLE hMainThread,
    DWORD pid,
    const std::wstring& hook64_dll,
    const std::wstring& hook32_dll,
    const std::vector<uint8_t>& blob,
    bool do_inject,
    bool keep_suspended = false,
    std::wstring* err_out = nullptr) {

    DebugSetProcessKillOnExit(FALSE);

#if defined(_M_AMD64)
    const PeArch target_arch = detect_process_arch(hProcess);
    const bool is_wow64_target = (target_arch == PeArch::X86);
    const std::wstring& chosen_dll = is_wow64_target ? hook32_dll : hook64_dll;
#else
    (void)hook64_dll;
    const bool is_wow64_target = false;
    const std::wstring& chosen_dll = hook32_dll;
#endif

    if (do_inject && chosen_dll.empty()) {
        do_inject = false;
    }

    void* oep = nullptr;
    uint8_t orig_oep_byte = 0;
    bool oep_armed = false;
    bool ready_to_inject = false;

    DEBUG_EVENT ev{};
    while (WaitForDebugEvent(&ev, 15000)) {
        DWORD cont = DBG_CONTINUE;

        if (ev.dwProcessId != pid) {
            ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, DBG_CONTINUE);
            continue;
        }

        switch (ev.dwDebugEventCode) {
        case CREATE_PROCESS_DEBUG_EVENT:
            oep = ev.u.CreateProcessInfo.lpStartAddress;
            if (!oep && ev.u.CreateProcessInfo.lpBaseOfImage) {
                auto* img_base = static_cast<uint8_t*>(ev.u.CreateProcessInfo.lpBaseOfImage);
                IMAGE_DOS_HEADER dos{};
                SIZE_T rd = 0;
                if (ReadProcessMemory(hProcess, img_base, &dos, sizeof(dos), &rd) && rd == sizeof(dos) &&
                    dos.e_magic == IMAGE_DOS_SIGNATURE && dos.e_lfanew > 0) {
                    DWORD sig = 0;
                    IMAGE_FILE_HEADER fh{};
                    uint32_t entry_rva = 0;
                    auto* nt_addr = img_base + dos.e_lfanew;
                    if (ReadProcessMemory(hProcess, nt_addr, &sig, sizeof(sig), &rd) && sig == IMAGE_NT_SIGNATURE &&
                        ReadProcessMemory(hProcess, nt_addr + sizeof(DWORD), &fh, sizeof(fh), &rd) &&
                        ReadProcessMemory(hProcess, nt_addr + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER) + 16,
                                          &entry_rva, sizeof(entry_rva), &rd) && entry_rva != 0) {
                        oep = img_base + entry_rva;
                    }
                }
            }
            if (ev.u.CreateProcessInfo.hFile) CloseHandle(ev.u.CreateProcessInfo.hFile);
            break;

        case LOAD_DLL_DEBUG_EVENT:
            if (ev.u.LoadDll.hFile) CloseHandle(ev.u.LoadDll.hFile);
            break;

        case EXCEPTION_DEBUG_EVENT: {
            const DWORD code = ev.u.Exception.ExceptionRecord.ExceptionCode;
            void* exc_addr = ev.u.Exception.ExceptionRecord.ExceptionAddress;

            if (!do_inject) {
                if (code == EXCEPTION_BREAKPOINT || code == kStatusWx86Breakpoint) {
                    if (keep_suspended) SuspendThread(hMainThread);
                    ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, DBG_CONTINUE);
                    DebugActiveProcessStop(pid);
                    return true;
                }
                cont = DBG_EXCEPTION_NOT_HANDLED;
                break;
            }

            // Stage 1: Initial loader breakpoint -> arm 1-byte INT3 at OEP
            // For WOW64 targets debugged from x64, wait for STATUS_WX86_BREAKPOINT so 32-bit Ldr is active.
            const bool is_initial_bp = is_wow64_target
                ? (code == kStatusWx86Breakpoint)
                : (code == EXCEPTION_BREAKPOINT);

            if (!oep_armed && is_initial_bp) {
                if (oep) {
                    SIZE_T rd = 0;
                    if (ReadProcessMemory(hProcess, oep, &orig_oep_byte, 1, &rd) && rd == 1) {
                        uint8_t int3 = 0xCC;
                        if (write_memory_and_flush(hProcess, oep, &int3, 1)) {
                            oep_armed = true;
                        }
                    }
                }
                if (!oep_armed) {
                    if (err_out) *err_out = L"Failed to arm OEP breakpoint";
                    if (keep_suspended) SuspendThread(hMainThread);
                    ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, DBG_CONTINUE);
                    DebugActiveProcessStop(pid);
                    return false;
                }
                break;
            }

            // For WOW64 target debugged from x64, ignore the earlier 64-bit initial breakpoint cleanly.
            if (!oep_armed && is_wow64_target && code == EXCEPTION_BREAKPOINT) {
                break;
            }

            // Stage 2: OEP breakpoint hit -> Loader Lock is completely released!
            if (oep_armed && (code == EXCEPTION_BREAKPOINT || code == kStatusWx86Breakpoint) && exc_addr == oep) {
                write_memory_and_flush(hProcess, oep, &orig_oep_byte, 1);

#if defined(_M_AMD64)
                if (is_wow64_target) {
                    WOW64_CONTEXT ctx32{};
                    ctx32.ContextFlags = WOW64_CONTEXT_CONTROL;
                    if (Wow64GetThreadContext(hMainThread, &ctx32)) {
                        ctx32.Eip -= 1;
                        Wow64SetThreadContext(hMainThread, &ctx32);
                    }
                } else {
                    CONTEXT ctx{};
                    ctx.ContextFlags = CONTEXT_CONTROL;
                    if (GetThreadContext(hMainThread, &ctx)) {
                        ctx.Rip -= 1;
                        SetThreadContext(hMainThread, &ctx);
                    }
                }
#else
                CONTEXT ctx{};
                ctx.ContextFlags = CONTEXT_CONTROL;
                if (GetThreadContext(hMainThread, &ctx)) {
                    ctx.Eip -= 1;
                    SetThreadContext(hMainThread, &ctx);
                }
#endif
                SuspendThread(hMainThread);
                ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, DBG_CONTINUE);
                DebugActiveProcessStop(pid);
                ready_to_inject = true;
                break;
            }

            cont = DBG_EXCEPTION_NOT_HANDLED;
            break;
        }

        case EXIT_PROCESS_DEBUG_EVENT:
            ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, DBG_CONTINUE);
            DebugActiveProcessStop(pid);
            return false;

        default:
            break;
        }

        if (ready_to_inject) break;
        ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, cont);
    }

    if (!ready_to_inject) {
        if (oep_armed && oep) write_memory_and_flush(hProcess, oep, &orig_oep_byte, 1);
        DebugActiveProcessStop(pid);
        if (err_out) *err_out = L"Did not reach target OEP";
        return false;
    }

    bool ok = false;
#if defined(_M_AMD64)
    if (is_wow64_target) {
        ok = inject_wow64_from_x64_loaded(hProcess, hook32_dll, blob, err_out);
    } else {
        ok = inject_same_arch_loaded(hProcess, hook64_dll, blob, err_out);
    }
#else
    ok = inject_same_arch_loaded(hProcess, hook32_dll, blob, err_out);
#endif

    if (!keep_suspended) {
        ResumeThread(hMainThread);
    }
    return ok;
}

// Attach to an already-created CREATE_SUSPENDED same-arch child process via DebugActiveProcess,
// arm OEP breakpoint (after Loader Lock release), detach, inject matching DLL + policy blob, and resume.
inline bool inject_suspended_same_arch_child(
    DWORD pid,
    DWORD main_tid,
    const std::wstring& dll_path,
    const std::vector<uint8_t>& blob,
    bool keep_suspended,
    std::wstring* err_out = nullptr) {

    HANDLE hProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    HANDLE hMainThread = OpenThread(THREAD_ALL_ACCESS, FALSE, main_tid);
    if (!hProcess || !hMainThread) {
        if (hMainThread) CloseHandle(hMainThread);
        if (hProcess) CloseHandle(hProcess);
        if (err_out) *err_out = L"Failed to open spawned child process/thread";
        return false;
    }

    if (!DebugActiveProcess(pid)) {
        CloseHandle(hMainThread);
        CloseHandle(hProcess);
        if (err_out) *err_out = L"DebugActiveProcess failed on child";
        return false;
    }
    DebugSetProcessKillOnExit(FALSE);

    void* oep = nullptr;
    uint8_t orig_oep_byte = 0;
    bool oep_armed = false;
    bool main_resumed = false;
    bool ready = false;

    DEBUG_EVENT ev{};
    while (WaitForDebugEvent(&ev, 15000)) {
        DWORD cont = DBG_CONTINUE;
        if (ev.dwProcessId != pid) {
            ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, DBG_CONTINUE);
            continue;
        }
        switch (ev.dwDebugEventCode) {
        case CREATE_PROCESS_DEBUG_EVENT:
            oep = ev.u.CreateProcessInfo.lpStartAddress;
            if (!oep && ev.u.CreateProcessInfo.lpBaseOfImage) {
                auto* img_base = static_cast<uint8_t*>(ev.u.CreateProcessInfo.lpBaseOfImage);
                IMAGE_DOS_HEADER dos{};
                SIZE_T rd = 0;
                if (ReadProcessMemory(hProcess, img_base, &dos, sizeof(dos), &rd) && rd == sizeof(dos) &&
                    dos.e_magic == IMAGE_DOS_SIGNATURE && dos.e_lfanew > 0) {
                    DWORD sig = 0;
                    IMAGE_FILE_HEADER fh{};
                    uint32_t entry_rva = 0;
                    auto* nt_addr = img_base + dos.e_lfanew;
                    if (ReadProcessMemory(hProcess, nt_addr, &sig, sizeof(sig), &rd) && sig == IMAGE_NT_SIGNATURE &&
                        ReadProcessMemory(hProcess, nt_addr + sizeof(DWORD), &fh, sizeof(fh), &rd) &&
                        ReadProcessMemory(hProcess, nt_addr + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER) + 16,
                                          &entry_rva, sizeof(entry_rva), &rd) && entry_rva != 0) {
                        oep = img_base + entry_rva;
                    }
                }
            }
            if (ev.u.CreateProcessInfo.hFile) CloseHandle(ev.u.CreateProcessInfo.hFile);
            break;
        case LOAD_DLL_DEBUG_EVENT:
            if (ev.u.LoadDll.hFile) CloseHandle(ev.u.LoadDll.hFile);
            break;
        case EXCEPTION_DEBUG_EVENT: {
            const DWORD code = ev.u.Exception.ExceptionRecord.ExceptionCode;
            void* exc_addr = ev.u.Exception.ExceptionRecord.ExceptionAddress;
            if (code == EXCEPTION_BREAKPOINT || code == kStatusWx86Breakpoint) {
                if (!oep_armed && oep) {
                    SIZE_T rd = 0;
                    if (ReadProcessMemory(hProcess, oep, &orig_oep_byte, 1, &rd) && rd == 1) {
                        uint8_t int3 = 0xCC;
                        if (write_memory_and_flush(hProcess, oep, &int3, 1)) {
                            oep_armed = true;
                        }
                    }
                    if (oep_armed && !main_resumed) {
                        ResumeThread(hMainThread);
                        main_resumed = true;
                    }
                    break;
                }
                if (oep_armed && ev.dwThreadId == main_tid && exc_addr == oep) {
                    write_memory_and_flush(hProcess, oep, &orig_oep_byte, 1);
                    CONTEXT ctx{};
                    ctx.ContextFlags = CONTEXT_CONTROL;
                    if (GetThreadContext(hMainThread, &ctx)) {
#if defined(_M_AMD64)
                        ctx.Rip -= 1;
#else
                        ctx.Eip -= 1;
#endif
                        SetThreadContext(hMainThread, &ctx);
                    }
                    SuspendThread(hMainThread);
                    ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, DBG_CONTINUE);
                    DebugActiveProcessStop(pid);
                    ready = true;
                    break;
                }
                break;
            }
            cont = DBG_EXCEPTION_NOT_HANDLED;
            break;
        }
        case EXIT_PROCESS_DEBUG_EVENT:
            ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, DBG_CONTINUE);
            DebugActiveProcessStop(pid);
            CloseHandle(hMainThread);
            CloseHandle(hProcess);
            return false;
        default:
            break;
        }
        if (ready) break;
        ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, cont);
    }

    if (!ready) {
        if (oep_armed && oep) write_memory_and_flush(hProcess, oep, &orig_oep_byte, 1);
        DebugActiveProcessStop(pid);
        if (!keep_suspended && !main_resumed) ResumeThread(hMainThread);
        CloseHandle(hMainThread);
        CloseHandle(hProcess);
        if (err_out) *err_out = L"Spawned child did not reach OEP";
        return false;
    }

    bool ok = inject_same_arch_loaded(hProcess, dll_path, blob, err_out);
    if (!keep_suspended) {
        ResumeThread(hMainThread);
    }
    CloseHandle(hMainThread);
    CloseHandle(hProcess);
    return ok;
}

} // namespace bridle::inject
