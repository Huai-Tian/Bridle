#pragma once

#include "common/path_util.hpp"

#include <cstdint>
#include <cstring>
#include <regex>
#include <string>
#include <string_view>
#include <vector>

namespace bridle {

// ABI-independent binary policy blob pushed from bridle.exe to bridle_hook64.dll / bridle_hook32.dll.
// Contains ONLY restriction clauses and runtime metadata — zero target-matching rules.
constexpr uint32_t kPolicyBlobMagic = 0x50445242; // 'BRDP'
constexpr uint32_t kPolicyBlobVersion = 6;

constexpr uint32_t kListModeBlacklist = 0;
constexpr uint32_t kListModeWhitelist = 1;

constexpr uint32_t kNetFlagMaskMac = 1u << 0;
constexpr uint32_t kNetFlagHideArp = 1u << 1;
constexpr uint32_t kNetFlagHideLan = 1u << 2;
constexpr uint32_t kNetFlagHideProxy = 1u << 3;

struct PolicyData {
    std::wstring rule_label;      // Matched rule name(s) for stats file grouping
    std::wstring bridle_exe_path; // Full path to bridle.exe (used by x86 DLL when spawning x64 children)
    std::wstring hook64_dll_path; // Full path to bridle_hook64.dll
    std::wstring hook32_dll_path; // Full path to bridle_hook32.dll
    std::wstring stats_file_path; // Stats JSON output path

    // File system restrictions (pre-normalized lowercase DOS paths / regexes)
    uint32_t fs_mode{kListModeBlacklist};
    std::vector<std::wstring> fs_hide_literals;
    std::vector<std::wstring> fs_hide_globs;
    std::vector<std::wstring> fs_hide_regexes;

    std::vector<std::wstring> fs_allow_literals;
    std::vector<std::wstring> fs_allow_globs;
    std::vector<std::wstring> fs_allow_regexes;

    // Process restrictions (lowercase globs / regexes)
    uint32_t proc_mode{kListModeBlacklist};
    std::vector<std::wstring> proc_hide_globs;
    std::vector<std::wstring> proc_hide_regexes;
    std::vector<std::wstring> proc_allow_globs;
    std::vector<std::wstring> proc_allow_regexes;

    // Registry restrictions (lowercase NT \registry\... literals / globs / regexes)
    uint32_t reg_mode{kListModeBlacklist};
    std::vector<std::wstring> reg_hide_literals;
    std::vector<std::wstring> reg_hide_globs;
    std::vector<std::wstring> reg_hide_regexes;
    std::vector<std::wstring> reg_allow_literals;
    std::vector<std::wstring> reg_allow_globs;
    std::vector<std::wstring> reg_allow_regexes;
    std::wstring reg_fake_machine_guid; // Empty = do not spoof MachineGuid
    std::wstring reg_fake_product_id;   // Empty = do not spoof Windows ProductId
    uint32_t fp_has_volume_serial{0};   // 1 = spoof GetVolumeInformation volume serial
    uint32_t fp_volume_serial{0};
    std::wstring fp_computer_name;      // Empty = do not spoof GetComputerName(Ex)

    // Local network environment & fingerprint restrictions
    uint32_t net_flags{0};
    std::wstring net_fake_mac; // Empty = default 02:00:00:00:00:01 when mask_mac is enabled
    std::vector<std::wstring> net_hide_adapter_globs;
    std::vector<std::wstring> net_hide_adapter_regexes;
    std::vector<uint32_t> net_hide_ports;

    bool has_net_restriction() const {
        return net_flags != 0 || !net_hide_adapter_globs.empty() ||
               !net_hide_adapter_regexes.empty() || !net_hide_ports.empty();
    }

    bool has_fp_restriction() const {
        return !reg_fake_machine_guid.empty() || !reg_fake_product_id.empty() ||
               fp_has_volume_serial != 0 || !fp_computer_name.empty();
    }

    bool has_any_restriction() const {
        return fs_mode == kListModeWhitelist || proc_mode == kListModeWhitelist || reg_mode == kListModeWhitelist ||
               !fs_hide_literals.empty() || !fs_hide_globs.empty() || !fs_hide_regexes.empty() ||
               !proc_hide_globs.empty() || !proc_hide_regexes.empty() ||
               !reg_hide_literals.empty() || !reg_hide_globs.empty() || !reg_hide_regexes.empty() ||
               has_fp_restriction() ||
               has_net_restriction();
    }
};

struct PolicyBlobHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t total_bytes;
    uint32_t reserved;
};

namespace detail {

inline void write_u32(std::vector<uint8_t>& buf, uint32_t v) {
    const auto* p = reinterpret_cast<const uint8_t*>(&v);
    buf.insert(buf.end(), p, p + sizeof(v));
}

inline void write_wstr(std::vector<uint8_t>& buf, const std::wstring& s) {
    uint32_t chars = static_cast<uint32_t>(s.size());
    write_u32(buf, chars);
    if (chars > 0) {
        const auto* p = reinterpret_cast<const uint8_t*>(s.data());
        buf.insert(buf.end(), p, p + static_cast<size_t>(chars) * sizeof(wchar_t));
    }
}

inline void write_vec(std::vector<uint8_t>& buf, const std::vector<std::wstring>& vec) {
    write_u32(buf, static_cast<uint32_t>(vec.size()));
    for (const auto& s : vec) write_wstr(buf, s);
}

inline void write_u32_vec(std::vector<uint8_t>& buf, const std::vector<uint32_t>& vec) {
    write_u32(buf, static_cast<uint32_t>(vec.size()));
    for (uint32_t v : vec) write_u32(buf, v);
}

} // namespace detail

inline std::vector<uint8_t> serialize_policy_blob(const PolicyData& p) {
    std::vector<uint8_t> buf;
    buf.resize(sizeof(PolicyBlobHeader), 0);

    detail::write_wstr(buf, p.rule_label);
    detail::write_wstr(buf, p.bridle_exe_path);
    detail::write_wstr(buf, p.hook64_dll_path);
    detail::write_wstr(buf, p.hook32_dll_path);
    detail::write_wstr(buf, p.stats_file_path);

    detail::write_u32(buf, p.fs_mode);
    detail::write_vec(buf, p.fs_hide_literals);
    detail::write_vec(buf, p.fs_hide_globs);
    detail::write_vec(buf, p.fs_hide_regexes);
    detail::write_vec(buf, p.fs_allow_literals);
    detail::write_vec(buf, p.fs_allow_globs);
    detail::write_vec(buf, p.fs_allow_regexes);
    detail::write_u32(buf, p.proc_mode);
    detail::write_vec(buf, p.proc_hide_globs);
    detail::write_vec(buf, p.proc_hide_regexes);
    detail::write_vec(buf, p.proc_allow_globs);
    detail::write_vec(buf, p.proc_allow_regexes);
    detail::write_u32(buf, p.reg_mode);
    detail::write_vec(buf, p.reg_hide_literals);
    detail::write_vec(buf, p.reg_hide_globs);
    detail::write_vec(buf, p.reg_hide_regexes);
    detail::write_vec(buf, p.reg_allow_literals);
    detail::write_vec(buf, p.reg_allow_globs);
    detail::write_vec(buf, p.reg_allow_regexes);
    detail::write_wstr(buf, p.reg_fake_machine_guid);
    detail::write_wstr(buf, p.reg_fake_product_id);
    detail::write_u32(buf, p.fp_has_volume_serial);
    detail::write_u32(buf, p.fp_volume_serial);
    detail::write_wstr(buf, p.fp_computer_name);
    detail::write_u32(buf, p.net_flags);
    detail::write_wstr(buf, p.net_fake_mac);
    detail::write_vec(buf, p.net_hide_adapter_globs);
    detail::write_vec(buf, p.net_hide_adapter_regexes);
    detail::write_u32_vec(buf, p.net_hide_ports);

    PolicyBlobHeader hdr{};
    hdr.magic = kPolicyBlobMagic;
    hdr.version = kPolicyBlobVersion;
    hdr.total_bytes = static_cast<uint32_t>(buf.size());
    hdr.reserved = 0;
    std::memcpy(buf.data(), &hdr, sizeof(hdr));
    return buf;
}

inline bool deserialize_policy_blob(const void* data, PolicyData& out) {
    if (!data) return false;
    PolicyBlobHeader hdr{};
    std::memcpy(&hdr, data, sizeof(hdr));
    if (hdr.magic != kPolicyBlobMagic || hdr.version != kPolicyBlobVersion ||
        hdr.total_bytes < sizeof(PolicyBlobHeader) || hdr.total_bytes > 16u * 1024u * 1024u) {
        return false;
    }

    const auto* bytes = static_cast<const uint8_t*>(data);
    size_t off = sizeof(PolicyBlobHeader);
    size_t total = hdr.total_bytes;

    auto read_u32 = [&](uint32_t& v) -> bool {
        if (off + sizeof(uint32_t) > total) return false;
        std::memcpy(&v, bytes + off, sizeof(uint32_t));
        off += sizeof(uint32_t);
        return true;
    };
    auto read_wstr = [&](std::wstring& s) -> bool {
        uint32_t chars = 0;
        if (!read_u32(chars)) return false;
        size_t byte_len = static_cast<size_t>(chars) * sizeof(wchar_t);
        if (off + byte_len > total) return false;
        s.resize(chars);
        if (byte_len > 0) std::memcpy(s.data(), bytes + off, byte_len);
        off += byte_len;
        return true;
    };
    auto read_vec = [&](std::vector<std::wstring>& vec) -> bool {
        uint32_t count = 0;
        if (!read_u32(count) || count > 65536u) return false;
        vec.clear();
        vec.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            std::wstring s;
            if (!read_wstr(s)) return false;
            vec.push_back(std::move(s));
        }
        return true;
    };

    auto read_u32_vec = [&](std::vector<uint32_t>& vec) -> bool {
        uint32_t count = 0;
        if (!read_u32(count) || count > 65536u) return false;
        vec.clear();
        vec.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t v = 0;
            if (!read_u32(v)) return false;
            vec.push_back(v);
        }
        return true;
    };

    return read_wstr(out.rule_label) &&
           read_wstr(out.bridle_exe_path) &&
           read_wstr(out.hook64_dll_path) &&
           read_wstr(out.hook32_dll_path) &&
           read_wstr(out.stats_file_path) &&
           read_u32(out.fs_mode) &&
           read_vec(out.fs_hide_literals) &&
           read_vec(out.fs_hide_globs) &&
           read_vec(out.fs_hide_regexes) &&
           read_vec(out.fs_allow_literals) &&
           read_vec(out.fs_allow_globs) &&
           read_vec(out.fs_allow_regexes) &&
           read_u32(out.proc_mode) &&
           read_vec(out.proc_hide_globs) &&
           read_vec(out.proc_hide_regexes) &&
           read_vec(out.proc_allow_globs) &&
           read_vec(out.proc_allow_regexes) &&
           read_u32(out.reg_mode) &&
           read_vec(out.reg_hide_literals) &&
           read_vec(out.reg_hide_globs) &&
           read_vec(out.reg_hide_regexes) &&
           read_vec(out.reg_allow_literals) &&
           read_vec(out.reg_allow_globs) &&
           read_vec(out.reg_allow_regexes) &&
           read_wstr(out.reg_fake_machine_guid) &&
           read_wstr(out.reg_fake_product_id) &&
           read_u32(out.fp_has_volume_serial) &&
           read_u32(out.fp_volume_serial) &&
           read_wstr(out.fp_computer_name) &&
           read_u32(out.net_flags) &&
           read_wstr(out.net_fake_mac) &&
           read_vec(out.net_hide_adapter_globs) &&
           read_vec(out.net_hide_adapter_regexes) &&
           read_u32_vec(out.net_hide_ports);
}

// High-speed 3-tier filter engine compiled once at BridleInit().
// Hot path order: O(1) empty check -> literal prefix -> iterative glob -> precompiled regex.
class FilterEngine {
public:
    void compile(const PolicyData& p) {
        fs_mode_ = p.fs_mode;
        fs_hide_literals_ = p.fs_hide_literals;
        fs_hide_globs_ = p.fs_hide_globs;
        fs_allow_literals_ = p.fs_allow_literals;
        fs_allow_globs_ = p.fs_allow_globs;
        proc_mode_ = p.proc_mode;
        proc_hide_globs_ = p.proc_hide_globs;
        proc_allow_globs_ = p.proc_allow_globs;
        reg_mode_ = p.reg_mode;
        reg_hide_literals_ = p.reg_hide_literals;
        reg_hide_globs_ = p.reg_hide_globs;
        reg_allow_literals_ = p.reg_allow_literals;
        reg_allow_globs_ = p.reg_allow_globs;
        fake_machine_guid_ = p.reg_fake_machine_guid;
        fake_product_id_ = p.reg_fake_product_id;
        has_volume_serial_ = (p.fp_has_volume_serial != 0);
        fake_volume_serial_ = p.fp_volume_serial;
        fake_computer_name_ = p.fp_computer_name;
        net_flags_ = p.net_flags;
        parse_mac_bytes(p.net_fake_mac, fake_mac_bytes_);
        net_hide_adapter_globs_ = p.net_hide_adapter_globs;
        net_hide_ports_ = p.net_hide_ports;
        std::sort(net_hide_ports_.begin(), net_hide_ports_.end());
        net_hide_ports_.erase(std::unique(net_hide_ports_.begin(), net_hide_ports_.end()), net_hide_ports_.end());

        compile_regex_list(p.fs_hide_regexes, fs_hide_regexes_);
        compile_regex_list(p.fs_allow_regexes, fs_allow_regexes_);
        compile_regex_list(p.proc_hide_regexes, proc_hide_regexes_);
        compile_regex_list(p.proc_allow_regexes, proc_allow_regexes_);
        compile_regex_list(p.reg_hide_regexes, reg_hide_regexes_);
        compile_regex_list(p.reg_allow_regexes, reg_allow_regexes_);
        compile_regex_list(p.net_hide_adapter_regexes, net_hide_adapter_regexes_);
    }

    bool has_fs_rules() const {
        return fs_mode_ == kListModeWhitelist ||
               !fs_hide_literals_.empty() || !fs_hide_globs_.empty() || !fs_hide_regexes_.empty();
    }

    bool has_proc_rules() const {
        return proc_mode_ == kListModeWhitelist ||
               !proc_hide_globs_.empty() || !proc_hide_regexes_.empty();
    }

    bool has_reg_rules() const {
        return reg_mode_ == kListModeWhitelist || !fake_machine_guid_.empty() || !fake_product_id_.empty() ||
               !reg_hide_literals_.empty() || !reg_hide_globs_.empty() || !reg_hide_regexes_.empty();
    }

    bool has_fake_machine_guid() const { return !fake_machine_guid_.empty(); }
    const std::wstring& fake_machine_guid() const { return fake_machine_guid_; }
    bool has_fake_product_id() const { return !fake_product_id_.empty(); }
    const std::wstring& fake_product_id() const { return fake_product_id_; }
    bool has_fake_volume_serial() const { return has_volume_serial_; }
    uint32_t fake_volume_serial() const { return fake_volume_serial_; }
    bool has_fake_computer_name() const { return !fake_computer_name_.empty(); }
    const std::wstring& fake_computer_name() const { return fake_computer_name_; }
    const uint8_t* fake_mac_bytes() const { return fake_mac_bytes_; }

    bool has_net_rules() const {
        return net_flags_ != 0 || !net_hide_adapter_globs_.empty() ||
               !net_hide_adapter_regexes_.empty() || !net_hide_ports_.empty();
    }

    bool net_mask_mac() const { return (net_flags_ & kNetFlagMaskMac) != 0; }
    bool net_hide_arp() const { return (net_flags_ & kNetFlagHideArp) != 0; }
    bool net_hide_lan() const { return (net_flags_ & kNetFlagHideLan) != 0; }
    bool net_hide_proxy() const { return (net_flags_ & kNetFlagHideProxy) != 0; }
    bool has_adapter_rules() const {
        return net_mask_mac() || !net_hide_adapter_globs_.empty() || !net_hide_adapter_regexes_.empty();
    }
    bool has_port_rules() const { return !net_hide_ports_.empty(); }

    bool is_adapter_hidden(std::wstring_view text) const {
        if (text.empty()) return false;
        for (const auto& gl : net_hide_adapter_globs_) {
            if (wildcard_match(gl, text)) return true;
        }
        return match_any_regex(net_hide_adapter_regexes_, text);
    }

    bool is_port_hidden(uint16_t port) const {
        if (port == 0 || net_hide_ports_.empty()) return false;
        return std::binary_search(net_hide_ports_.begin(), net_hide_ports_.end(), static_cast<uint32_t>(port));
    }

    // Fast directory-level pruning for NtQueryDirectoryFile:
    // If all FS hide rules are literal paths, skip scanning directories that cannot possibly
    // contain or reside inside any hidden path (e.g. C:\Windows\System32 with 4,000+ entries).
    bool can_dir_contain_hidden(std::wstring_view norm_parent_dir) const {
        if (!has_fs_rules()) return false;
        if (fs_mode_ == kListModeWhitelist) return true;
        if (!fs_hide_globs_.empty() || !fs_hide_regexes_.empty()) return true;
        if (norm_parent_dir.empty()) return true;

        for (const auto& lit : fs_hide_literals_) {
            // Case 1: parent dir itself is inside or equal to hidden literal
            if (literal_path_matches(lit, norm_parent_dir)) return true;
            // Case 2: hidden literal lives under parent dir
            if (literal_path_matches(norm_parent_dir, lit)) return true;
        }
        return false;
    }

    bool is_path_hidden(std::wstring_view norm_dos_path) const {
        if (!has_fs_rules() || norm_dos_path.empty()) return false;

        auto matches_allow = [&](bool include_ancestors) -> bool {
            for (const auto& lit : fs_allow_literals_) {
                if (literal_path_matches(lit, norm_dos_path)) return true;
                if (include_ancestors && literal_path_matches(norm_dos_path, lit)) return true;
            }
            for (const auto& gl : fs_allow_globs_) {
                if (glob_path_matches(gl, norm_dos_path)) return true;
                if (include_ancestors && glob_path_is_ancestor(gl, norm_dos_path)) return true;
            }
            return match_any_regex(fs_allow_regexes_, norm_dos_path);
        };
        auto matches_hide = [&]() -> bool {
            for (const auto& lit : fs_hide_literals_) {
                if (literal_path_matches(lit, norm_dos_path)) return true;
            }
            for (const auto& gl : fs_hide_globs_) {
                if (glob_path_matches(gl, norm_dos_path)) return true;
            }
            return match_any_regex(fs_hide_regexes_, norm_dos_path);
        };

        if (fs_mode_ == kListModeWhitelist) {
            if (matches_hide()) return true;
            if (matches_allow(/*include_ancestors=*/true)) return false;
            return true;
        }

        // Blacklist mode: allow overrides hide
        if (matches_allow(/*include_ancestors=*/false)) return false;
        return matches_hide();
    }

    bool is_process_hidden(std::wstring_view proc_name) const {
        if (!has_proc_rules() || proc_name.empty()) return false;
        auto matches_allow = [&]() -> bool {
            for (const auto& gl : proc_allow_globs_) {
                if (wildcard_match(gl, proc_name)) return true;
            }
            return match_any_regex(proc_allow_regexes_, proc_name);
        };
        auto matches_hide = [&]() -> bool {
            for (const auto& gl : proc_hide_globs_) {
                if (wildcard_match(gl, proc_name)) return true;
            }
            return match_any_regex(proc_hide_regexes_, proc_name);
        };

        if (proc_mode_ == kListModeWhitelist) {
            if (matches_hide()) return true;
            if (matches_allow()) return false;
            return true;
        }
        if (matches_allow()) return false;
        return matches_hide();
    }

    bool is_reg_hidden(std::wstring_view norm_reg_path) const {
        if (!has_reg_rules() || norm_reg_path.empty()) return false;

        // Automatically cover 32-bit WOW64 redirected keys (\registry\machine\software\wow6432node\...)
        // against canonical HKLM\Software\... rules.
        std::wstring canonical;
        static constexpr std::wstring_view kWow64Pfx = L"\\registry\\machine\\software\\wow6432node\\";
        if (norm_reg_path.size() > kWow64Pfx.size() &&
            norm_reg_path.compare(0, kWow64Pfx.size(), kWow64Pfx) == 0) {
            canonical = L"\\registry\\machine\\software\\";
            canonical.append(norm_reg_path.substr(kWow64Pfx.size()));
        }

        auto matches_hide = [&]() -> bool {
            if (match_reg_hide_single(norm_reg_path)) return true;
            return !canonical.empty() && match_reg_hide_single(canonical);
        };
        auto matches_allow = [&](bool include_ancestors) -> bool {
            if (match_reg_allow_single(norm_reg_path, include_ancestors)) return true;
            return !canonical.empty() && match_reg_allow_single(canonical, include_ancestors);
        };

        if (reg_mode_ == kListModeWhitelist) {
            if (matches_hide()) return true;
            if (matches_allow(/*include_ancestors=*/true)) return false;
            return true;
        }
        if (matches_allow(/*include_ancestors=*/false)) return false;
        return matches_hide();
    }

private:
    bool match_reg_hide_single(std::wstring_view norm_reg_path) const {
        for (const auto& lit : reg_hide_literals_) {
            if (literal_reg_matches(lit, norm_reg_path)) return true;
        }
        for (const auto& gl : reg_hide_globs_) {
            if (glob_path_matches(gl, norm_reg_path)) return true;
        }
        return match_any_regex(reg_hide_regexes_, norm_reg_path);
    }

    bool match_reg_allow_single(std::wstring_view norm_reg_path, bool include_ancestors) const {
        for (const auto& lit : reg_allow_literals_) {
            if (literal_reg_matches(lit, norm_reg_path)) return true;
            if (include_ancestors && literal_reg_matches(norm_reg_path, lit)) return true;
        }
        for (const auto& gl : reg_allow_globs_) {
            if (glob_path_matches(gl, norm_reg_path)) return true;
            if (include_ancestors && glob_path_is_ancestor(gl, norm_reg_path)) return true;
        }
        return match_any_regex(reg_allow_regexes_, norm_reg_path);
    }
    static void compile_regex_list(const std::vector<std::wstring>& src, std::vector<std::wregex>& dst) {
        dst.clear();
        dst.reserve(src.size());
        constexpr auto kFlags = std::regex_constants::ECMAScript |
                                std::regex_constants::icase |
                                std::regex_constants::optimize;
        for (const auto& pat : src) {
            if (pat.empty()) continue;
            try {
                dst.emplace_back(pat, kFlags);
            } catch (const std::regex_error&) {
                // Invalid regexes are rejected at CLI validation time; ignore defensively inside DLL.
            }
        }
    }

    static bool match_any_regex(const std::vector<std::wregex>& list, std::wstring_view text) {
        if (list.empty()) return false;
        const wchar_t* beg = text.data();
        const wchar_t* end = text.data() + text.size();
        for (const auto& re : list) {
            try {
                if (std::regex_search(beg, end, re)) return true;
            } catch (const std::regex_error&) {
            }
        }
        return false;
    }

    uint32_t fs_mode_{kListModeBlacklist};
    std::vector<std::wstring> fs_hide_literals_;
    std::vector<std::wstring> fs_hide_globs_;
    std::vector<std::wregex> fs_hide_regexes_;

    std::vector<std::wstring> fs_allow_literals_;
    std::vector<std::wstring> fs_allow_globs_;
    std::vector<std::wregex> fs_allow_regexes_;

    uint32_t proc_mode_{kListModeBlacklist};
    std::vector<std::wstring> proc_hide_globs_;
    std::vector<std::wregex> proc_hide_regexes_;
    std::vector<std::wstring> proc_allow_globs_;
    std::vector<std::wregex> proc_allow_regexes_;

    uint32_t reg_mode_{kListModeBlacklist};
    std::vector<std::wstring> reg_hide_literals_;
    std::vector<std::wstring> reg_hide_globs_;
    std::vector<std::wregex> reg_hide_regexes_;
    std::vector<std::wstring> reg_allow_literals_;
    std::vector<std::wstring> reg_allow_globs_;
    std::vector<std::wregex> reg_allow_regexes_;

    static void parse_mac_bytes(std::wstring_view text, uint8_t out[6]) {
        out[0] = 0x02; out[1] = 0x00; out[2] = 0x00;
        out[3] = 0x00; out[4] = 0x00; out[5] = 0x01;
        if (text.empty()) return;
        uint8_t tmp[6]{};
        size_t idx = 0;
        size_t i = 0;
        auto hex_val = [](wchar_t c) -> int {
            if (c >= L'0' && c <= L'9') return c - L'0';
            if (c >= L'a' && c <= L'f') return 10 + (c - L'a');
            if (c >= L'A' && c <= L'F') return 10 + (c - L'A');
            return -1;
        };
        while (i < text.size() && idx < 6) {
            while (i < text.size() && (text[i] == L':' || text[i] == L'-' || text[i] == L' ')) ++i;
            if (i + 1 >= text.size()) return;
            int hi = hex_val(text[i]);
            int lo = hex_val(text[i + 1]);
            if (hi < 0 || lo < 0) return;
            tmp[idx++] = static_cast<uint8_t>((hi << 4) | lo);
            i += 2;
        }
        if (idx == 6) {
            std::memcpy(out, tmp, 6);
        }
    }

    uint32_t net_flags_{0};
    uint8_t fake_mac_bytes_[6]{0x02, 0x00, 0x00, 0x00, 0x00, 0x01};
    std::wstring fake_machine_guid_;
    std::wstring fake_product_id_;
    bool has_volume_serial_{false};
    uint32_t fake_volume_serial_{0};
    std::wstring fake_computer_name_;
    std::vector<std::wstring> net_hide_adapter_globs_;
    std::vector<std::wregex> net_hide_adapter_regexes_;
    std::vector<uint32_t> net_hide_ports_;
};

} // namespace bridle
