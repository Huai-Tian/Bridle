#pragma once

#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <cstring>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace bridle {

inline std::wstring utf8_to_wide(std::string_view s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring w(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), len);
    return w;
}

inline std::string wide_to_utf8(std::wstring_view w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string s(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), len, nullptr, nullptr);
    return s;
}

inline std::wstring to_lower_copy(std::wstring_view s) {
    std::wstring out;
    out.reserve(s.size());
    for (wchar_t c : s) {
        if (c >= L'A' && c <= L'Z') {
            out.push_back(static_cast<wchar_t>(c - L'A' + L'a'));
        } else {
            out.push_back(static_cast<wchar_t>(std::towlower(c)));
        }
    }
    return out;
}

inline bool starts_with_ci(std::wstring_view str, std::wstring_view pfx) {
    if (str.size() < pfx.size()) return false;
    for (size_t i = 0; i < pfx.size(); ++i) {
        if (std::towlower(str[i]) != std::towlower(pfx[i])) return false;
    }
    return true;
}

inline bool ends_with_ci(std::wstring_view str, std::wstring_view sfx) {
    if (str.size() < sfx.size()) return false;
    size_t off = str.size() - sfx.size();
    for (size_t i = 0; i < sfx.size(); ++i) {
        if (std::towlower(str[off + i]) != std::towlower(sfx[i])) return false;
    }
    return true;
}

inline std::wstring extract_basename(std::wstring_view path) {
    auto pos = path.find_last_of(L"\\/");
    return std::wstring((pos == std::wstring_view::npos) ? path : path.substr(pos + 1));
}

inline std::wstring sanitize_filename(std::wstring_view raw) {
    std::wstring s = to_lower_copy(raw);
    for (wchar_t& c : s) {
        if (c == L'\\' || c == L'/' || c == L':' || c == L'*' || c == L'?' ||
            c == L'"' || c == L'<' || c == L'>' || c == L'|' || c == L' ') {
            c = L'_';
        }
    }
    if (s.empty()) s = L"default";
    return s;
}

// Normalize a DOS or NT path into lowercase DOS form ("c:\foo\bar") with no trailing slash (except "c:\").
inline std::wstring normalize_dos_path(std::wstring_view raw) {
    std::wstring s(raw);
    for (wchar_t& c : s) {
        if (c == L'/') c = L'\\';
    }
    if (starts_with_ci(s, L"\\??\\UNC\\") || starts_with_ci(s, L"\\\\?\\UNC\\")) {
        s = L"\\\\" + s.substr(8);
    } else if (starts_with_ci(s, L"\\??\\") || starts_with_ci(s, L"\\\\?\\") || starts_with_ci(s, L"\\\\.\\")) {
        s.erase(0, 4);
    }
    std::wstring collapsed;
    collapsed.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'\\' && i > 0 && s[i - 1] == L'\\' && !(i == 1 && s[0] == L'\\')) {
            continue;
        }
        collapsed.push_back(s[i]);
    }
    while (collapsed.size() > 3 && collapsed.back() == L'\\') {
        collapsed.pop_back();
    }
    return to_lower_copy(collapsed);
}

// Expand Windows 8.3 short path components (e.g. "C:\Users\RUNNER~1\...") to canonical long paths.
// O(1) no-op when '~' is absent. Walks up to the deepest existing ancestor if the leaf does not exist yet.
inline std::wstring expand_short_path_best_effort(std::wstring_view norm_dos_path) {
    if (norm_dos_path.find(L'~') == std::wstring_view::npos) {
        return std::wstring(norm_dos_path);
    }
    std::wstring probe(norm_dos_path);
    std::wstring suffix;
    for (;;) {
        wchar_t buf[MAX_PATH * 4]{};
        DWORD n = GetLongPathNameW(probe.c_str(), buf, static_cast<DWORD>(std::size(buf)));
        if (n > 0 && n < std::size(buf)) {
            std::wstring expanded(buf, n);
            if (!suffix.empty()) {
                if (!expanded.empty() && expanded.back() != L'\\' && suffix.front() != L'\\') {
                    expanded.push_back(L'\\');
                }
                expanded += suffix;
            }
            return normalize_dos_path(expanded);
        }
        auto slash = probe.find_last_of(L'\\');
        if (slash == std::wstring::npos || slash <= 2) {
            return std::wstring(norm_dos_path);
        }
        suffix = probe.substr(slash) + suffix;
        probe.resize(slash);
    }
}

// Normalize registry path: map HKLM / HKCU to lowercase NT kernel form (\registry\machine / \registry\user\*).
inline std::wstring normalize_reg_path(std::wstring_view raw) {
    std::wstring low = to_lower_copy(raw);
    std::wstring s;
    s.reserve(low.size());
    for (wchar_t c : low) {
        if (c == L'/') c = L'\\';
        if (c == L'\\' && !s.empty() && s.back() == L'\\') continue;
        s.push_back(c);
    }
    while (!s.empty() && s.back() == L'\\') s.pop_back();
    auto replace_prefix = [&](std::wstring_view pfx, std::wstring_view repl) {
        if (s == pfx) {
            s = std::wstring(repl);
            return true;
        }
        if (s.size() > pfx.size() && s.compare(0, pfx.size(), pfx) == 0 && s[pfx.size()] == L'\\') {
            s = std::wstring(repl) + s.substr(pfx.size());
            return true;
        }
        return false;
    };
    if (!replace_prefix(L"hklm", L"\\registry\\machine")) {
        replace_prefix(L"hkey_local_machine", L"\\registry\\machine");
    }
    if (!replace_prefix(L"hkcu", L"\\registry\\user\\*")) {
        replace_prefix(L"hkey_current_user", L"\\registry\\user\\*");
    }
    return s;
}

inline std::wstring expand_env_vars(std::wstring_view input) {
    if (input.find(L'%') == std::wstring_view::npos) return std::wstring(input);
    std::wstring src(input);
    DWORD needed = ExpandEnvironmentStringsW(src.c_str(), nullptr, 0);
    if (needed == 0) return src;
    std::wstring out(needed, L'\0');
    DWORD written = ExpandEnvironmentStringsW(src.c_str(), out.data(), needed);
    if (written == 0) return src;
    if (!out.empty() && out.back() == L'\0') out.pop_back();
    return out;
}

inline std::wstring regex_escape(std::wstring_view lit) {
    std::wstring out;
    out.reserve(lit.size() * 2);
    for (wchar_t c : lit) {
        switch (c) {
        case L'\\': case L'.': case L'^': case L'$': case L'|':
        case L'(': case L')': case L'[': case L']': case L'{':
        case L'}': case L'*': case L'+': case L'?':
            out.push_back(L'\\');
            out.push_back(c);
            break;
        default:
            out.push_back(c);
            break;
        }
    }
    return out;
}

// Expand %ENV% placeholders inside a regex pattern while escaping regex metacharacters
// in the expanded environment variable value (so "C:\Users\Alice" becomes "C:\\Users\\Alice").
inline std::wstring expand_env_vars_for_regex(std::wstring_view pat) {
    if (pat.find(L'%') == std::wstring_view::npos) return std::wstring(pat);
    std::wstring out;
    out.reserve(pat.size() + 32);
    size_t i = 0;
    while (i < pat.size()) {
        if (pat[i] == L'%') {
            size_t end = pat.find(L'%', i + 1);
            if (end != std::wstring_view::npos && end > i + 1) {
                std::wstring var_name(pat.substr(i + 1, end - i - 1));
                wchar_t buf[MAX_PATH * 4]{};
                DWORD n = GetEnvironmentVariableW(var_name.c_str(), buf, static_cast<DWORD>(std::size(buf)));
                if (n > 0 && n < std::size(buf)) {
                    out += regex_escape(std::wstring_view(buf, n));
                    i = end + 1;
                    continue;
                }
            }
        }
        out.push_back(pat[i++]);
    }
    return out;
}

// Translate friendly HKCU\ / HKLM\ prefixes in regex registry rules to NT kernel registry paths.
inline std::wstring preprocess_reg_regex(std::wstring_view pat) {
    std::wstring s = expand_env_vars_for_regex(pat);
    bool anchored = !s.empty() && s[0] == L'^';
    std::wstring_view body = anchored ? std::wstring_view(s).substr(1) : std::wstring_view(s);
    auto try_replace = [&](std::wstring_view pfx, std::wstring_view repl) -> bool {
        if (starts_with_ci(body, pfx)) {
            s = (anchored ? L"^" : L"") + std::wstring(repl) + std::wstring(body.substr(pfx.size()));
            return true;
        }
        return false;
    };
    if (!try_replace(L"hkcu\\\\", L"\\\\registry\\\\user\\\\[^\\\\]+\\\\") &&
        !try_replace(L"hkey_current_user\\\\", L"\\\\registry\\\\user\\\\[^\\\\]+\\\\") &&
        !try_replace(L"hklm\\\\", L"\\\\registry\\\\machine\\\\")) {
        try_replace(L"hkey_local_machine\\\\", L"\\\\registry\\\\machine\\\\");
    }
    return s;
}

inline bool is_regex_pattern(std::wstring_view raw) {
    return raw.size() >= 3 && (raw[0] == L'r' || raw[0] == L'R') &&
           (raw[1] == L'e' || raw[1] == L'E') && raw[2] == L':';
}

inline bool is_regex_pattern_utf8(std::string_view raw) {
    return raw.size() >= 3 && (raw[0] == 'r' || raw[0] == 'R') &&
           (raw[1] == 'e' || raw[1] == 'E') && raw[2] == ':';
}

inline bool has_glob_chars(std::wstring_view s) {
    return s.find(L'*') != std::wstring_view::npos || s.find(L'?') != std::wstring_view::npos;
}

// Iterative O(n) case-insensitive glob matching supporting '*' and '?'
inline bool wildcard_match(std::wstring_view pattern, std::wstring_view text) {
    size_t p = 0, t = 0;
    size_t star_p = std::wstring_view::npos;
    size_t star_t = 0;
    while (t < text.size()) {
        if (p < pattern.size() && (pattern[p] == L'?' || std::towlower(pattern[p]) == std::towlower(text[t]))) {
            ++p;
            ++t;
        } else if (p < pattern.size() && pattern[p] == L'*') {
            star_p = p++;
            star_t = t;
        } else if (star_p != std::wstring_view::npos) {
            p = star_p + 1;
            t = ++star_t;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == L'*') ++p;
    return p == pattern.size();
}

// Exact directory/file prefix match: pattern "d:\secret" matches "d:\secret" and "d:\secret\a.txt"
// (but NOT "d:\secret2"). Both inputs must be lowercase normalized DOS paths.
inline bool literal_path_matches(std::wstring_view pattern, std::wstring_view norm_path) {
    if (pattern.empty() || norm_path.empty()) return false;
    if (norm_path == pattern) return true;
    if (norm_path.size() > pattern.size() &&
        norm_path.compare(0, pattern.size(), pattern) == 0 &&
        (pattern.back() == L'\\' || norm_path[pattern.size()] == L'\\')) {
        return true;
    }
    return false;
}

// Glob path match: also matches descendants of a matched directory/key glob.
inline bool glob_path_matches(std::wstring_view pattern, std::wstring_view norm_path) {
    if (pattern.empty() || norm_path.empty()) return false;
    if (wildcard_match(pattern, norm_path)) return true;
    std::wstring child_pat(pattern);
    if (child_pat.back() != L'\\') child_pat.push_back(L'\\');
    child_pat.push_back(L'*');
    return wildcard_match(child_pat, norm_path);
}

// Returns true if norm_path is a strict or equal segment-wise ancestor of glob pattern
// (e.g. "\registry\user\s-1-5\software" is an ancestor of "\registry\user\*\software\mytool").
inline bool glob_path_is_ancestor(std::wstring_view pattern, std::wstring_view norm_path) {
    if (pattern.empty() || norm_path.empty()) return false;
    size_t pi = 0, ni = 0;
    while (pi < pattern.size() && pattern[pi] == L'\\') ++pi;
    while (ni < norm_path.size() && norm_path[ni] == L'\\') ++ni;
    if (ni >= norm_path.size()) return false;

    while (ni < norm_path.size()) {
        if (pi >= pattern.size()) return false;
        size_t p_end = pattern.find(L'\\', pi);
        if (p_end == std::wstring_view::npos) p_end = pattern.size();
        size_t n_end = norm_path.find(L'\\', ni);
        if (n_end == std::wstring_view::npos) n_end = norm_path.size();

        std::wstring_view p_seg = pattern.substr(pi, p_end - pi);
        std::wstring_view n_seg = norm_path.substr(ni, n_end - ni);
        if (!wildcard_match(p_seg, n_seg)) return false;

        pi = (p_end < pattern.size()) ? (p_end + 1) : pattern.size();
        ni = (n_end < norm_path.size()) ? (n_end + 1) : norm_path.size();
        while (pi < pattern.size() && pattern[pi] == L'\\') ++pi;
        while (ni < norm_path.size() && norm_path[ni] == L'\\') ++ni;
    }
    return true;
}

// Exact registry key prefix match: "\registry\machine\foo" matches itself and "\registry\machine\foo\bar".
inline bool literal_reg_matches(std::wstring_view pattern, std::wstring_view norm_reg) {
    if (pattern.empty() || norm_reg.empty()) return false;
    if (norm_reg == pattern) return true;
    if (norm_reg.size() > pattern.size() &&
        norm_reg.compare(0, pattern.size(), pattern) == 0 &&
        norm_reg[pattern.size()] == L'\\') {
        return true;
    }
    return false;
}

// Check if a filename has a standard Windows native executable extension.
inline bool has_executable_extension(std::wstring_view path) {
    return ends_with_ci(path, L".exe") || ends_with_ci(path, L".com") || ends_with_ci(path, L".scr");
}

enum class PeArch : uint32_t {
    Unknown = 0,
    X64 = 64,
    X86 = 32,
};

struct PeInfo {
    bool valid{false};
    PeArch arch{PeArch::Unknown};
    bool is_dll{false};
    uint32_t entry_rva{0};
};

inline PeInfo inspect_pe_file(const std::wstring& path) {
    PeInfo info;
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return info;

    IMAGE_DOS_HEADER dos{};
    DWORD rd = 0;
    if (!ReadFile(hFile, &dos, sizeof(dos), &rd, nullptr) || rd != sizeof(dos) ||
        dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0) {
        CloseHandle(hFile);
        return info;
    }

    LARGE_INTEGER pos{};
    pos.QuadPart = dos.e_lfanew;
    if (!SetFilePointerEx(hFile, pos, nullptr, FILE_BEGIN)) {
        CloseHandle(hFile);
        return info;
    }

    DWORD sig = 0;
    IMAGE_FILE_HEADER fh{};
    if (!ReadFile(hFile, &sig, sizeof(sig), &rd, nullptr) || rd != sizeof(sig) || sig != IMAGE_NT_SIGNATURE ||
        !ReadFile(hFile, &fh, sizeof(fh), &rd, nullptr) || rd != sizeof(fh)) {
        CloseHandle(hFile);
        return info;
    }

    if (fh.Machine == IMAGE_FILE_MACHINE_AMD64) {
        IMAGE_OPTIONAL_HEADER64 opt{};
        if (ReadFile(hFile, &opt, sizeof(opt), &rd, nullptr) && rd == sizeof(opt) &&
            opt.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
            info.valid = true;
            info.arch = PeArch::X64;
            info.is_dll = (fh.Characteristics & IMAGE_FILE_DLL) != 0;
            info.entry_rva = opt.AddressOfEntryPoint;
        }
    } else if (fh.Machine == IMAGE_FILE_MACHINE_I386) {
        IMAGE_OPTIONAL_HEADER32 opt{};
        if (ReadFile(hFile, &opt, sizeof(opt), &rd, nullptr) && rd == sizeof(opt) &&
            opt.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
            info.valid = true;
            info.arch = PeArch::X86;
            info.is_dll = (fh.Characteristics & IMAGE_FILE_DLL) != 0;
            info.entry_rva = opt.AddressOfEntryPoint;
        }
    }

    CloseHandle(hFile);
    return info;
}

// Read the RVA of an exported symbol directly from a PE32 or PE32+ file on disk.
// Works identically from x64 or x86 callers without loading the target image.
inline bool read_pe_export_rva(const std::wstring& pe_path, std::string_view export_name, uint32_t& out_rva) {
    out_rva = 0;
    HANDLE hFile = CreateFileW(pe_path.c_str(), GENERIC_READ,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER fsize{};
    if (!GetFileSizeEx(hFile, &fsize) || fsize.QuadPart <= 0 || fsize.QuadPart > 64LL * 1024 * 1024) {
        CloseHandle(hFile);
        return false;
    }
    HANDLE hMap = CreateFileMappingW(hFile, nullptr, PAGE_READONLY, 0, 0, nullptr);
    CloseHandle(hFile);
    if (!hMap) return false;

    const auto* base = static_cast<const uint8_t*>(MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0));
    CloseHandle(hMap);
    if (!base) return false;

    const size_t size = static_cast<size_t>(fsize.QuadPart);
    bool found = false;

    do {
        if (size < sizeof(IMAGE_DOS_HEADER)) break;
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) break;
        const size_t nt_off = static_cast<size_t>(dos->e_lfanew);
        if (nt_off + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER) + sizeof(WORD) > size) break;

        DWORD sig = 0;
        std::memcpy(&sig, base + nt_off, sizeof(sig));
        if (sig != IMAGE_NT_SIGNATURE) break;

        const auto* fh = reinterpret_cast<const IMAGE_FILE_HEADER*>(base + nt_off + sizeof(DWORD));
        const size_t opt_off = nt_off + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER);
        WORD magic = 0;
        std::memcpy(&magic, base + opt_off, sizeof(magic));

        IMAGE_DATA_DIRECTORY exp_dir{};
        if (magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
            if (opt_off + sizeof(IMAGE_OPTIONAL_HEADER64) > size) break;
            const auto* opt = reinterpret_cast<const IMAGE_OPTIONAL_HEADER64*>(base + opt_off);
            if (opt->NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXPORT) break;
            exp_dir = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
        } else if (magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
            if (opt_off + sizeof(IMAGE_OPTIONAL_HEADER32) > size) break;
            const auto* opt = reinterpret_cast<const IMAGE_OPTIONAL_HEADER32*>(base + opt_off);
            if (opt->NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXPORT) break;
            exp_dir = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
        } else {
            break;
        }
        if (exp_dir.VirtualAddress == 0 || exp_dir.Size == 0) break;

        const size_t sec_off = opt_off + fh->SizeOfOptionalHeader;
        if (sec_off + static_cast<size_t>(fh->NumberOfSections) * sizeof(IMAGE_SECTION_HEADER) > size) break;
        const auto* secs = reinterpret_cast<const IMAGE_SECTION_HEADER*>(base + sec_off);

        auto rva_to_off = [&](uint32_t rva, size_t& file_off) -> bool {
            for (WORD i = 0; i < fh->NumberOfSections; ++i) {
                uint32_t va = secs[i].VirtualAddress;
                uint32_t vsz = secs[i].Misc.VirtualSize ? secs[i].Misc.VirtualSize : secs[i].SizeOfRawData;
                if (rva >= va && rva < va + vsz) {
                    size_t off = static_cast<size_t>(secs[i].PointerToRawData) + (rva - va);
                    if (off < size) {
                        file_off = off;
                        return true;
                    }
                }
            }
            return false;
        };

        size_t exp_off = 0;
        if (!rva_to_off(exp_dir.VirtualAddress, exp_off) ||
            exp_off + sizeof(IMAGE_EXPORT_DIRECTORY) > size) break;
        const auto* ed = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + exp_off);

        size_t names_off = 0, ords_off = 0, funcs_off = 0;
        if (!rva_to_off(ed->AddressOfNames, names_off) ||
            !rva_to_off(ed->AddressOfNameOrdinals, ords_off) ||
            !rva_to_off(ed->AddressOfFunctions, funcs_off)) break;

        if (names_off + static_cast<size_t>(ed->NumberOfNames) * sizeof(uint32_t) > size ||
            ords_off + static_cast<size_t>(ed->NumberOfNames) * sizeof(uint16_t) > size ||
            funcs_off + static_cast<size_t>(ed->NumberOfFunctions) * sizeof(uint32_t) > size) break;

        const auto* names = reinterpret_cast<const uint32_t*>(base + names_off);
        const auto* ords = reinterpret_cast<const uint16_t*>(base + ords_off);
        const auto* funcs = reinterpret_cast<const uint32_t*>(base + funcs_off);

        for (uint32_t i = 0; i < ed->NumberOfNames; ++i) {
            size_t n_off = 0;
            if (!rva_to_off(names[i], n_off)) continue;
            const char* name_ptr = reinterpret_cast<const char*>(base + n_off);
            size_t max_len = size - n_off;
            size_t len = 0;
            while (len < max_len && name_ptr[len] != '\0') ++len;
            if (std::string_view(name_ptr, len) == export_name) {
                uint16_t ord = ords[i];
                if (ord < ed->NumberOfFunctions) {
                    out_rva = funcs[ord];
                    found = true;
                }
                break;
            }
        }
    } while (false);

    UnmapViewOfFile(base);
    return found;
}

} // namespace bridle
