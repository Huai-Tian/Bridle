#pragma once

#include <cstdint>
#include <optional>
#include <regex>
#include <string>
#include <unordered_map>
#include <vector>

#include "common/path_util.hpp"
#include "common/policy.hpp"

namespace bridle::cli {

struct RuleDocument {
    std::string id;        // filename stem (e.g. "some-app")
    std::wstring file_path;
    int version{1};
    std::string name;
    bool enabled{true};
    std::vector<std::string> extends;

    std::vector<std::string> target_include;
    std::vector<std::string> target_exclude;

    std::optional<uint32_t> fs_mode;
    std::vector<std::string> fs_hide;
    std::vector<std::string> fs_allow;
    std::optional<uint32_t> proc_mode;
    std::vector<std::string> proc_hide;
    std::vector<std::string> proc_allow;
    std::optional<uint32_t> reg_mode;
    std::vector<std::string> reg_hide;
    std::vector<std::string> reg_allow;
    std::string reg_fake_machine_guid;
    std::string reg_fake_product_id;
    std::string fp_fake_volume_serial;
    std::string fp_fake_computer_name;

    std::vector<std::string> net_hide_adapters;
    std::vector<uint32_t> net_hide_ports;
    std::optional<bool> net_mask_mac;
    std::string net_fake_mac;
    std::optional<bool> net_hide_arp;
    std::optional<bool> net_hide_lan;
    std::optional<bool> net_hide_proxy;
};

enum class TargetPatternKind {
    Directory,    // e.g. "C:\Program Files\SomeApp" -> recursive PE executables inside
    ExactFile,    // e.g. "D:\Tools\app.exe"
    BareFilename, // e.g. "app.exe"
    Glob,         // e.g. "D:\Tools\*\*.exe"
    Regex,        // e.g. "re:^D:\\Tools\\.*\\.exe$"
};

struct TargetPattern {
    TargetPatternKind kind{TargetPatternKind::Directory};
    std::string raw;
    std::wstring normalized; // normalized lowercase path, basename, or preprocessed regex
    bool has_regex{false};
    std::wregex compiled_regex;

    bool matches_exe(std::wstring_view norm_exe_path) const;
    // Returns a static root directory on disk to scan for IFEO discovery, or empty if unanchored.
    std::wstring extract_scan_root() const;
};

struct CompiledRule {
    RuleDocument doc;
    std::vector<TargetPattern> includes;
    std::vector<TargetPattern> excludes;
    PolicyData restrictions; // Merged with any `extends` base rules

    bool has_targets() const { return !includes.empty(); }
    bool matches_target(std::wstring_view norm_exe_path) const;
};

struct DiscoveredExe {
    std::wstring full_path;
    std::wstring basename_lower;
    PeArch arch{PeArch::Unknown};
    std::string rule_id;
};

struct DiscoveryReport {
    std::vector<DiscoveredExe> executables;
    std::vector<std::wstring> unique_ifeo_names; // sorted unique lowercase basenames
    std::vector<std::string> warnings;
};

struct StatEvent {
    std::string kind;
    std::string proc;
    std::string target;
    uint64_t count{0};
    int64_t last_ms{0};
};

struct RuleStats {
    std::string rule;
    uint64_t total_blocked{0};
    std::vector<StatEvent> events;
};

std::wstring get_home_dir(const std::wstring& self_dir);
std::wstring get_rules_dir(const std::wstring& home_dir);
std::wstring get_stats_dir(const std::wstring& home_dir);

class RuleSet {
public:
    // Load and validate every *.json in rules_dir, resolving `extends` and compiling regexes.
    bool load_directory(const std::wstring& rules_dir, std::vector<std::string>& errors);

    // Load a single explicit rule file (resolving `extends` from rules_dir if present).
    bool load_single(const std::wstring& rule_file, const std::wstring& rules_dir, std::vector<std::string>& errors);

    const std::vector<CompiledRule>& rules() const { return rules_; }

    // Scan directories / static roots declared in enabled rules to discover all executable PEs for IFEO.
    DiscoveryReport discover_targets() const;

    // Match an executable full path against all enabled rules and compile a merged PolicyData.
    // Returns true if at least one rule matched AND produced non-empty restrictions.
    bool compile_policy_for_exe(
        const std::wstring& target_full_path,
        const std::wstring& bridle_exe_path,
        const std::wstring& hook64_dll_path,
        const std::wstring& hook32_dll_path,
        const std::wstring& stats_dir,
        PolicyData& out_policy,
        std::vector<std::string>& out_matched_ids,
        bool force_all_rules = false) const;

private:
    std::vector<CompiledRule> rules_;
};

std::vector<RuleStats> load_stats(const std::wstring& stats_dir, const std::wstring& filter_rule);
bool clear_stats(const std::wstring& stats_dir, const std::wstring& filter_rule);

} // namespace bridle::cli
