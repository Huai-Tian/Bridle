#include "cli/rule_engine.hpp"
#include "common/mini_json.hpp"

#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <unordered_set>

namespace fs = std::filesystem;

namespace bridle::cli {

namespace {

bool read_utf8_file(const std::wstring& path, std::string& out) {
    std::ifstream f(fs::path(path), std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

void read_string_array(const json::Value* obj, const std::string& key, std::vector<std::string>& out) {
    if (!obj || !obj->is_object()) return;
    const auto* v = obj->get(key);
    if (!v || !v->is_array()) return;
    for (const auto& item : v->as_array()) {
        if (item.is_string() && !item.as_string().empty()) {
            out.push_back(item.as_string());
        }
    }
}

bool parse_rule_json_file(const std::wstring& path, RuleDocument& doc, std::string& err_out) {
    std::string raw;
    if (!read_utf8_file(path, raw)) {
        err_out = "Cannot read rule file: " + wide_to_utf8(path);
        return false;
    }
    try {
        auto root = json::parse(raw);
        if (!root.is_object()) {
            err_out = wide_to_utf8(path) + ": JSON root must be an object";
            return false;
        }
        doc = RuleDocument{};
        doc.file_path = path;
        doc.id = wide_to_utf8(to_lower_copy(fs::path(path).stem().wstring()));

        if (const auto* v = root.get("version"); v && v->is_int()) {
            doc.version = static_cast<int>(v->as_int());
        }
        if (doc.version != 1) {
            err_out = wide_to_utf8(path) + ": unsupported version (expected 1)";
            return false;
        }
        if (const auto* v = root.get("name"); v && v->is_string()) doc.name = v->as_string();
        else doc.name = doc.id;
        if (const auto* v = root.get("enabled"); v && v->is_bool()) doc.enabled = v->as_bool();
        read_string_array(&root, "extends", doc.extends);

        if (const auto* tgt = root.get("target"); tgt && tgt->is_object()) {
            read_string_array(tgt, "include", doc.target_include);
            read_string_array(tgt, "exclude", doc.target_exclude);
        }

        auto parse_mode_field = [&](const json::Value* obj, std::optional<uint32_t>& out_mode, const char* ctx) -> bool {
            if (!obj || !obj->is_object()) return true;
            const auto* mv = obj->get("mode");
            if (!mv || mv->is_null()) return true;
            if (!mv->is_string()) {
                err_out = wide_to_utf8(path) + ": " + ctx + " must be 'blacklist' or 'whitelist'";
                return false;
            }
            const auto& ms = mv->as_string();
            if (ms == "blacklist") out_mode = kListModeBlacklist;
            else if (ms == "whitelist") out_mode = kListModeWhitelist;
            else {
                err_out = wide_to_utf8(path) + ": invalid " + ctx + " '" + ms + "' (expected 'blacklist' or 'whitelist')";
                return false;
            }
            return true;
        };

        std::optional<uint32_t> top_mode;
        if (!parse_mode_field(&root, top_mode, "mode")) return false;
        if (top_mode.has_value()) {
            doc.fs_mode = top_mode;
            doc.proc_mode = top_mode;
            doc.reg_mode = top_mode;
        }

        if (const auto* res = root.get("restrict"); res && res->is_object()) {
            if (const auto* fs_obj = res->get("fs"); fs_obj && fs_obj->is_object()) {
                if (!parse_mode_field(fs_obj, doc.fs_mode, "restrict.fs.mode")) return false;
                read_string_array(fs_obj, "hide", doc.fs_hide);
                read_string_array(fs_obj, "allow", doc.fs_allow);
            }
            if (const auto* p_obj = res->get("process"); p_obj && p_obj->is_object()) {
                if (!parse_mode_field(p_obj, doc.proc_mode, "restrict.process.mode")) return false;
                read_string_array(p_obj, "hide", doc.proc_hide);
                read_string_array(p_obj, "allow", doc.proc_allow);
            }
            if (const auto* r_obj = res->get("registry"); r_obj && r_obj->is_object()) {
                if (!parse_mode_field(r_obj, doc.reg_mode, "restrict.registry.mode")) return false;
                read_string_array(r_obj, "hide", doc.reg_hide);
                read_string_array(r_obj, "allow", doc.reg_allow);
                if (const auto* v = r_obj->get("fake_machine_guid"); v && v->is_string()) {
                    doc.reg_fake_machine_guid = v->as_string();
                }
                if (const auto* v = r_obj->get("fake_product_id"); v && v->is_string()) {
                    doc.reg_fake_product_id = v->as_string();
                }
            }
            if (const auto* fp_obj = res->get("fingerprint"); fp_obj && fp_obj->is_object()) {
                if (const auto* v = fp_obj->get("machine_guid"); v && v->is_string()) doc.reg_fake_machine_guid = v->as_string();
                if (const auto* v = fp_obj->get("product_id"); v && v->is_string()) doc.reg_fake_product_id = v->as_string();
                if (const auto* v = fp_obj->get("volume_serial"); v && v->is_string()) doc.fp_fake_volume_serial = v->as_string();
                if (const auto* v = fp_obj->get("computer_name"); v && v->is_string()) doc.fp_fake_computer_name = v->as_string();
                if (const auto* v = fp_obj->get("mac"); v && v->is_string()) doc.net_fake_mac = v->as_string();
            }
            if (const auto* n_obj = res->get("network"); n_obj && n_obj->is_object()) {
                read_string_array(n_obj, "hide_adapters", doc.net_hide_adapters);
                if (const auto* v = n_obj->get("mask_mac"); v && v->is_bool()) doc.net_mask_mac = v->as_bool();
                if (const auto* v = n_obj->get("fake_mac"); v && v->is_string()) {
                    doc.net_fake_mac = v->as_string();
                }
                if (const auto* v = n_obj->get("hide_arp"); v && v->is_bool()) doc.net_hide_arp = v->as_bool();
                if (const auto* v = n_obj->get("hide_lan"); v && v->is_bool()) doc.net_hide_lan = v->as_bool();
                if (const auto* v = n_obj->get("hide_proxy"); v && v->is_bool()) doc.net_hide_proxy = v->as_bool();
                if (const auto* pa = n_obj->get("hide_ports"); pa && pa->is_array()) {
                    for (const auto& item : pa->as_array()) {
                        if (item.is_int()) {
                            int64_t p = item.as_int();
                            if (p >= 1 && p <= 65535) doc.net_hide_ports.push_back(static_cast<uint32_t>(p));
                        }
                    }
                }
            }
        }
        return true;
    } catch (const std::exception& e) {
        err_out = wide_to_utf8(path) + ": invalid JSON: " + e.what();
        return false;
    }
}

bool compile_target_pattern(const std::string& raw, TargetPattern& out, std::string& err_out) {
    out = TargetPattern{};
    out.raw = raw;
    std::wstring w = utf8_to_wide(raw);
    if (w.empty()) {
        err_out = "Empty target pattern";
        return false;
    }

    if (is_regex_pattern(w)) {
        out.kind = TargetPatternKind::Regex;
        std::wstring body = expand_env_vars_for_regex(std::wstring_view(w).substr(3));
        out.normalized = body;
        try {
            out.compiled_regex = std::wregex(
                body, std::regex_constants::ECMAScript | std::regex_constants::icase | std::regex_constants::optimize);
            out.has_regex = true;
        } catch (const std::regex_error& e) {
            err_out = "Invalid target regex '" + raw + "': " + e.what();
            return false;
        }
        return true;
    }

    std::wstring expanded = expand_env_vars(w);
    std::wstring norm = expand_short_path_best_effort(normalize_dos_path(expanded));
    out.normalized = norm;

    if (has_glob_chars(norm)) {
        out.kind = TargetPatternKind::Glob;
        return true;
    }

    if (norm.find(L'\\') == std::wstring::npos && has_executable_extension(norm)) {
        out.kind = TargetPatternKind::BareFilename;
        return true;
    }

    // Determine directory vs exact executable file:
    // If it exists as a directory -> Directory; if it has executable extension or exists as regular file -> ExactFile;
    // otherwise treat as Directory (even if not yet created).
    std::error_code ec;
    if (fs::is_directory(fs::path(norm), ec)) {
        out.kind = TargetPatternKind::Directory;
    } else if (has_executable_extension(norm) || fs::is_regular_file(fs::path(norm), ec)) {
        out.kind = TargetPatternKind::ExactFile;
    } else {
        out.kind = TargetPatternKind::Directory;
    }
    return true;
}

bool validate_and_append_fs_entry(
    const std::string& raw,
    std::vector<std::wstring>& literals,
    std::vector<std::wstring>& globs,
    std::vector<std::wstring>& regexes,
    std::string& err_out) {
    std::wstring w = utf8_to_wide(raw);
    if (w.empty()) return true;
    if (is_regex_pattern(w)) {
        std::wstring body = expand_env_vars_for_regex(std::wstring_view(w).substr(3));
        try {
            std::wregex test(body, std::regex_constants::ECMAScript | std::regex_constants::icase);
            (void)test;
        } catch (const std::regex_error& e) {
            err_out = "Invalid fs regex '" + raw + "': " + e.what();
            return false;
        }
        regexes.push_back(std::move(body));
        return true;
    }
    std::wstring norm = expand_short_path_best_effort(normalize_dos_path(expand_env_vars(w)));
    if (norm.empty()) return true;
    if (has_glob_chars(norm)) globs.push_back(std::move(norm));
    else literals.push_back(std::move(norm));
    return true;
}

bool validate_and_append_proc_entry(
    const std::string& raw,
    std::vector<std::wstring>& globs,
    std::vector<std::wstring>& regexes,
    std::string& err_out) {
    std::wstring w = utf8_to_wide(raw);
    if (w.empty()) return true;
    if (is_regex_pattern(w)) {
        std::wstring body = expand_env_vars_for_regex(std::wstring_view(w).substr(3));
        try {
            std::wregex test(body, std::regex_constants::ECMAScript | std::regex_constants::icase);
            (void)test;
        } catch (const std::regex_error& e) {
            err_out = "Invalid process regex '" + raw + "': " + e.what();
            return false;
        }
        regexes.push_back(std::move(body));
        return true;
    }
    globs.push_back(to_lower_copy(w));
    return true;
}

bool validate_and_append_reg_entry(
    const std::string& raw,
    std::vector<std::wstring>& literals,
    std::vector<std::wstring>& globs,
    std::vector<std::wstring>& regexes,
    std::string& err_out) {
    std::wstring w = utf8_to_wide(raw);
    if (w.empty()) return true;
    if (is_regex_pattern(w)) {
        std::wstring body = preprocess_reg_regex(std::wstring_view(w).substr(3));
        try {
            std::wregex test(body, std::regex_constants::ECMAScript | std::regex_constants::icase);
            (void)test;
        } catch (const std::regex_error& e) {
            err_out = "Invalid registry regex '" + raw + "': " + e.what();
            return false;
        }
        regexes.push_back(std::move(body));
        return true;
    }
    std::wstring norm = normalize_reg_path(expand_env_vars(w));
    if (norm.empty()) return true;
    if (has_glob_chars(norm)) globs.push_back(std::move(norm));
    else literals.push_back(std::move(norm));
    return true;
}

bool append_doc_restrictions(const RuleDocument& doc, PolicyData& dst, std::string& err_out) {
    if (doc.fs_mode.has_value()) dst.fs_mode = *doc.fs_mode;
    if (doc.proc_mode.has_value()) dst.proc_mode = *doc.proc_mode;
    if (doc.reg_mode.has_value()) dst.reg_mode = *doc.reg_mode;

    for (const auto& s : doc.fs_hide) {
        if (!validate_and_append_fs_entry(s, dst.fs_hide_literals, dst.fs_hide_globs, dst.fs_hide_regexes, err_out))
            return false;
    }
    for (const auto& s : doc.fs_allow) {
        if (!validate_and_append_fs_entry(s, dst.fs_allow_literals, dst.fs_allow_globs, dst.fs_allow_regexes, err_out))
            return false;
    }
    for (const auto& s : doc.proc_hide) {
        if (!validate_and_append_proc_entry(s, dst.proc_hide_globs, dst.proc_hide_regexes, err_out))
            return false;
    }
    for (const auto& s : doc.proc_allow) {
        if (!validate_and_append_proc_entry(s, dst.proc_allow_globs, dst.proc_allow_regexes, err_out))
            return false;
    }
    for (const auto& s : doc.reg_hide) {
        if (!validate_and_append_reg_entry(s, dst.reg_hide_literals, dst.reg_hide_globs, dst.reg_hide_regexes, err_out))
            return false;
    }
    for (const auto& s : doc.reg_allow) {
        if (!validate_and_append_reg_entry(s, dst.reg_allow_literals, dst.reg_allow_globs, dst.reg_allow_regexes, err_out))
            return false;
    }
    if (!doc.reg_fake_machine_guid.empty()) {
        dst.reg_fake_machine_guid = utf8_to_wide(doc.reg_fake_machine_guid);
    }
    if (!doc.reg_fake_product_id.empty()) {
        dst.reg_fake_product_id = utf8_to_wide(doc.reg_fake_product_id);
    }
    if (!doc.fp_fake_volume_serial.empty()) {
        std::string hex;
        for (char c : doc.fp_fake_volume_serial) {
            if (c == '-' || c == ':' || c == ' ') continue;
            if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) {
                hex.push_back(c);
            } else {
                err_out = "Invalid volume_serial '" + doc.fp_fake_volume_serial + "' (expected 8 hex digits like A4F2-1C9E)";
                return false;
            }
        }
        if (hex.size() != 8) {
            err_out = "Invalid volume_serial '" + doc.fp_fake_volume_serial + "' (expected 8 hex digits)";
            return false;
        }
        dst.fp_has_volume_serial = 1;
        dst.fp_volume_serial = static_cast<uint32_t>(std::stoul(hex, nullptr, 16));
    }
    if (!doc.fp_fake_computer_name.empty()) {
        dst.fp_computer_name = utf8_to_wide(doc.fp_fake_computer_name);
    }
    if (!doc.net_fake_mac.empty()) {
        // Validate 6 hex octets (e.g. 02:A1:3F:8C:44:19 or 02-A1-3F-8C-44-19)
        std::string hex;
        for (char c : doc.net_fake_mac) {
            if (c == ':' || c == '-' || c == ' ') continue;
            if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) {
                hex.push_back(c);
            } else {
                err_out = "Invalid fake_mac '" + doc.net_fake_mac + "' (expected 6 hex bytes like 02:A1:3F:8C:44:19)";
                return false;
            }
        }
        if (hex.size() != 12) {
            err_out = "Invalid fake_mac '" + doc.net_fake_mac + "' (expected 12 hex digits)";
            return false;
        }
        dst.net_fake_mac = utf8_to_wide(doc.net_fake_mac);
    }
    for (const auto& s : doc.net_hide_adapters) {
        if (!validate_and_append_proc_entry(s, dst.net_hide_adapter_globs, dst.net_hide_adapter_regexes, err_out))
            return false;
    }
    auto apply_flag = [&](const std::optional<bool>& opt, uint32_t bit) {
        if (!opt.has_value()) return;
        if (*opt) dst.net_flags |= bit;
        else dst.net_flags &= ~bit;
    };
    apply_flag(doc.net_mask_mac, kNetFlagMaskMac);
    apply_flag(doc.net_hide_arp, kNetFlagHideArp);
    apply_flag(doc.net_hide_lan, kNetFlagHideLan);
    apply_flag(doc.net_hide_proxy, kNetFlagHideProxy);
    for (uint32_t port : doc.net_hide_ports) {
        if (std::find(dst.net_hide_ports.begin(), dst.net_hide_ports.end(), port) == dst.net_hide_ports.end()) {
            dst.net_hide_ports.push_back(port);
        }
    }
    return true;
}

void append_unique_vec(std::vector<std::wstring>& dst, const std::vector<std::wstring>& src) {
    for (const auto& s : src) {
        if (std::find(dst.begin(), dst.end(), s) == dst.end()) {
            dst.push_back(s);
        }
    }
}

void merge_policy_restrictions(PolicyData& dst, const PolicyData& src) {
    if (src.fs_mode == kListModeWhitelist) dst.fs_mode = kListModeWhitelist;
    if (src.proc_mode == kListModeWhitelist) dst.proc_mode = kListModeWhitelist;
    if (src.reg_mode == kListModeWhitelist) dst.reg_mode = kListModeWhitelist;
    append_unique_vec(dst.fs_hide_literals, src.fs_hide_literals);
    append_unique_vec(dst.fs_hide_globs, src.fs_hide_globs);
    append_unique_vec(dst.fs_hide_regexes, src.fs_hide_regexes);
    append_unique_vec(dst.fs_allow_literals, src.fs_allow_literals);
    append_unique_vec(dst.fs_allow_globs, src.fs_allow_globs);
    append_unique_vec(dst.fs_allow_regexes, src.fs_allow_regexes);
    append_unique_vec(dst.proc_hide_globs, src.proc_hide_globs);
    append_unique_vec(dst.proc_hide_regexes, src.proc_hide_regexes);
    append_unique_vec(dst.proc_allow_globs, src.proc_allow_globs);
    append_unique_vec(dst.proc_allow_regexes, src.proc_allow_regexes);
    append_unique_vec(dst.reg_hide_literals, src.reg_hide_literals);
    append_unique_vec(dst.reg_hide_globs, src.reg_hide_globs);
    append_unique_vec(dst.reg_hide_regexes, src.reg_hide_regexes);
    append_unique_vec(dst.reg_allow_literals, src.reg_allow_literals);
    append_unique_vec(dst.reg_allow_globs, src.reg_allow_globs);
    append_unique_vec(dst.reg_allow_regexes, src.reg_allow_regexes);
    if (!src.reg_fake_machine_guid.empty()) dst.reg_fake_machine_guid = src.reg_fake_machine_guid;
    if (!src.reg_fake_product_id.empty()) dst.reg_fake_product_id = src.reg_fake_product_id;
    if (src.fp_has_volume_serial != 0) {
        dst.fp_has_volume_serial = 1;
        dst.fp_volume_serial = src.fp_volume_serial;
    }
    if (!src.fp_computer_name.empty()) dst.fp_computer_name = src.fp_computer_name;
    dst.net_flags |= src.net_flags;
    if (!src.net_fake_mac.empty()) dst.net_fake_mac = src.net_fake_mac;
    append_unique_vec(dst.net_hide_adapter_globs, src.net_hide_adapter_globs);
    append_unique_vec(dst.net_hide_adapter_regexes, src.net_hide_adapter_regexes);
    for (uint32_t port : src.net_hide_ports) {
        if (std::find(dst.net_hide_ports.begin(), dst.net_hide_ports.end(), port) == dst.net_hide_ports.end()) {
            dst.net_hide_ports.push_back(port);
        }
    }
}

bool resolve_extends_recursive(
    const RuleDocument& doc,
    const std::unordered_map<std::string, RuleDocument>& by_id,
    std::unordered_set<std::string>& visiting,
    PolicyData& out_restrictions,
    std::string& err_out) {
    if (!visiting.insert(doc.id).second) {
        err_out = "Circular 'extends' detected involving rule '" + doc.id + "'";
        return false;
    }
    for (const auto& base_raw : doc.extends) {
        std::string base_id = wide_to_utf8(to_lower_copy(utf8_to_wide(base_raw)));
        if (base_id.size() > 5 && base_id.compare(base_id.size() - 5, 5, ".json") == 0) {
            base_id.resize(base_id.size() - 5);
        }
        auto it = by_id.find(base_id);
        if (it == by_id.end()) {
            err_out = "Rule '" + doc.id + "' extends unknown rule '" + base_raw + "'";
            return false;
        }
        if (!resolve_extends_recursive(it->second, by_id, visiting, out_restrictions, err_out)) {
            return false;
        }
    }
    visiting.erase(doc.id);
    return append_doc_restrictions(doc, out_restrictions, err_out);
}

// Extract the longest static directory prefix from a Windows path regex (e.g. "^C:\\Program Files\\App_v[0-9]+\\.*").
std::wstring extract_regex_static_dir(std::wstring_view pat) {
    size_t i = 0;
    if (!pat.empty() && pat[0] == L'^') ++i;

    std::wstring literal;
    while (i < pat.size()) {
        wchar_t c = pat[i];
        if (c == L'\\') {
            if (i + 1 >= pat.size()) break;
            wchar_t nxt = pat[i + 1];
            // Character classes (\d, \w, \s, \D, \W, \S, \b, \B) end the literal prefix
            if (nxt == L'd' || nxt == L'D' || nxt == L'w' || nxt == L'W' ||
                nxt == L's' || nxt == L'S' || nxt == L'b' || nxt == L'B') {
                break;
            }
            literal.push_back(nxt);
            i += 2;
            continue;
        }
        if (c == L'.' || c == L'*' || c == L'+' || c == L'?' || c == L'[' ||
            c == L']' || c == L'(' || c == L')' || c == L'{' || c == L'}' ||
            c == L'|' || c == L'$' || c == L'^') {
            break;
        }
        // If next char is quantifier (*, ?, {), this char itself is optional/repeated -> stop before it
        if (i + 1 < pat.size() && (pat[i + 1] == L'*' || pat[i + 1] == L'?' || pat[i + 1] == L'{')) {
            break;
        }
        literal.push_back(c);
        ++i;
    }

    if (literal.size() < 3 || literal[1] != L':') return {};
    std::wstring norm = normalize_dos_path(literal);
    std::error_code ec;
    if (fs::is_directory(fs::path(norm), ec)) return norm;

    auto pos = norm.find_last_of(L'\\');
    if (pos == std::wstring::npos || pos < 2) return {};
    std::wstring parent = (pos == 2) ? norm.substr(0, 3) : norm.substr(0, pos);
    if (fs::is_directory(fs::path(parent), ec)) return parent;
    return {};
}

} // namespace

bool TargetPattern::matches_exe(std::wstring_view norm_exe_path) const {
    if (norm_exe_path.empty()) return false;
    switch (kind) {
    case TargetPatternKind::Directory:
        return literal_path_matches(normalized, norm_exe_path);
    case TargetPatternKind::ExactFile:
        return norm_exe_path == normalized;
    case TargetPatternKind::BareFilename:
        return extract_basename(norm_exe_path) == normalized;
    case TargetPatternKind::Glob:
        if (normalized.find(L'\\') == std::wstring::npos) {
            return wildcard_match(normalized, extract_basename(norm_exe_path));
        }
        return wildcard_match(normalized, norm_exe_path);
    case TargetPatternKind::Regex:
        if (!has_regex) return false;
        try {
            return std::regex_search(norm_exe_path.data(), norm_exe_path.data() + norm_exe_path.size(), compiled_regex);
        } catch (const std::regex_error&) {
            return false;
        }
    }
    return false;
}

std::wstring TargetPattern::extract_scan_root() const {
    switch (kind) {
    case TargetPatternKind::Directory:
        return normalized;
    case TargetPatternKind::ExactFile:
        return normalized;
    case TargetPatternKind::BareFilename:
        return {};
    case TargetPatternKind::Glob: {
        size_t first_wild = normalized.find_first_of(L"*?");
        if (first_wild == std::wstring::npos) return normalized;
        std::wstring pfx = normalized.substr(0, first_wild);
        auto slash = pfx.find_last_of(L'\\');
        if (slash == std::wstring::npos) return {};
        return (slash == 2 && pfx[1] == L':') ? pfx.substr(0, 3) : pfx.substr(0, slash);
    }
    case TargetPatternKind::Regex:
        return extract_regex_static_dir(normalized);
    }
    return {};
}

bool CompiledRule::matches_target(std::wstring_view norm_exe_path) const {
    if (!doc.enabled || includes.empty()) return false;
    bool inc = false;
    for (const auto& p : includes) {
        if (p.matches_exe(norm_exe_path)) {
            inc = true;
            break;
        }
    }
    if (!inc) return false;
    for (const auto& ex : excludes) {
        if (ex.matches_exe(norm_exe_path)) return false;
    }
    return true;
}

std::wstring get_home_dir(const std::wstring& self_dir) {
    wchar_t buf[MAX_PATH * 2]{};
    DWORD n = GetEnvironmentVariableW(L"BRIDLE_HOME", buf, static_cast<DWORD>(std::size(buf)));
    if (n > 0 && n < std::size(buf)) {
        return std::wstring(buf, n);
    }
    return self_dir;
}

std::wstring get_rules_dir(const std::wstring& home_dir) {
    return (fs::path(home_dir) / L"rules").wstring();
}

std::wstring get_stats_dir(const std::wstring& home_dir) {
    return (fs::path(home_dir) / L"stats").wstring();
}

bool RuleSet::load_directory(const std::wstring& rules_dir, std::vector<std::string>& errors) {
    rules_.clear();
    std::error_code ec;
    if (!fs::exists(fs::path(rules_dir), ec)) {
        return true;
    }

    std::vector<std::wstring> files;
    for (const auto& entry : fs::directory_iterator(fs::path(rules_dir), ec)) {
        if (entry.is_regular_file() && to_lower_copy(entry.path().extension().wstring()) == L".json") {
            files.push_back(entry.path().wstring());
        }
    }
    std::sort(files.begin(), files.end());

    std::unordered_map<std::string, RuleDocument> by_id;
    std::vector<std::string> order;
    for (const auto& f : files) {
        RuleDocument doc;
        std::string err;
        if (!parse_rule_json_file(f, doc, err)) {
            errors.push_back(std::move(err));
            continue;
        }
        order.push_back(doc.id);
        by_id[doc.id] = std::move(doc);
    }

    for (const auto& id : order) {
        const auto& doc = by_id[id];
        CompiledRule cr;
        cr.doc = doc;

        bool ok = true;
        for (const auto& inc_raw : doc.target_include) {
            TargetPattern tp;
            std::string err;
            if (!compile_target_pattern(inc_raw, tp, err)) {
                errors.push_back("[" + doc.id + "] " + err);
                ok = false;
            } else {
                cr.includes.push_back(std::move(tp));
            }
        }
        for (const auto& exc_raw : doc.target_exclude) {
            TargetPattern tp;
            std::string err;
            if (!compile_target_pattern(exc_raw, tp, err)) {
                errors.push_back("[" + doc.id + "] " + err);
                ok = false;
            } else {
                cr.excludes.push_back(std::move(tp));
            }
        }

        std::unordered_set<std::string> visiting;
        std::string err;
        if (!resolve_extends_recursive(doc, by_id, visiting, cr.restrictions, err)) {
            errors.push_back("[" + doc.id + "] " + err);
            ok = false;
        }

        if (ok) {
            rules_.push_back(std::move(cr));
        }
    }
    return errors.empty();
}

bool RuleSet::load_single(const std::wstring& rule_file, const std::wstring& rules_dir, std::vector<std::string>& errors) {
    rules_.clear();
    std::unordered_map<std::string, RuleDocument> by_id;

    // Pre-load rules_dir so `extends` inside the explicit rule file still works seamlessly.
    std::error_code ec;
    if (!rules_dir.empty() && fs::exists(fs::path(rules_dir), ec)) {
        for (const auto& entry : fs::directory_iterator(fs::path(rules_dir), ec)) {
            if (entry.is_regular_file() && to_lower_copy(entry.path().extension().wstring()) == L".json") {
                RuleDocument base;
                std::string ignore_err;
                if (parse_rule_json_file(entry.path().wstring(), base, ignore_err)) {
                    by_id[base.id] = std::move(base);
                }
            }
        }
    }

    RuleDocument doc;
    std::string err;
    if (!parse_rule_json_file(rule_file, doc, err)) {
        errors.push_back(std::move(err));
        return false;
    }
    by_id[doc.id] = doc;

    CompiledRule cr;
    cr.doc = doc;
    for (const auto& inc_raw : doc.target_include) {
        TargetPattern tp;
        if (!compile_target_pattern(inc_raw, tp, err)) {
            errors.push_back("[" + doc.id + "] " + err);
            return false;
        }
        cr.includes.push_back(std::move(tp));
    }
    for (const auto& exc_raw : doc.target_exclude) {
        TargetPattern tp;
        if (!compile_target_pattern(exc_raw, tp, err)) {
            errors.push_back("[" + doc.id + "] " + err);
            return false;
        }
        cr.excludes.push_back(std::move(tp));
    }
    std::unordered_set<std::string> visiting;
    if (!resolve_extends_recursive(doc, by_id, visiting, cr.restrictions, err)) {
        errors.push_back("[" + doc.id + "] " + err);
        return false;
    }
    rules_.push_back(std::move(cr));
    return true;
}

DiscoveryReport RuleSet::discover_targets() const {
    DiscoveryReport rep;
    std::set<std::wstring> ifeo_set;
    std::set<std::wstring> seen_per_rule;

    auto register_pe = [&](const std::wstring& full_path, const CompiledRule& cr) {
        std::wstring norm = normalize_dos_path(full_path);
        if (!cr.matches_target(norm)) return;
        std::wstring key = utf8_to_wide(cr.doc.id) + L"|" + norm;
        if (!seen_per_rule.insert(key).second) return;

        PeInfo pe = inspect_pe_file(norm);
        if (!pe.valid || pe.is_dll) return;

        std::wstring base = extract_basename(norm);
        ifeo_set.insert(base);
        rep.executables.push_back(DiscoveredExe{norm, base, pe.arch, cr.doc.id});
    };

    for (const auto& cr : rules_) {
        if (!cr.doc.enabled || !cr.has_targets()) continue;

        for (const auto& tp : cr.includes) {
            if (tp.kind == TargetPatternKind::BareFilename) {
                ifeo_set.insert(tp.normalized);
                rep.executables.push_back(DiscoveredExe{tp.normalized, tp.normalized, PeArch::Unknown, cr.doc.id});
                continue;
            }

            if (tp.kind == TargetPatternKind::ExactFile) {
                std::error_code ec;
                if (fs::is_regular_file(fs::path(tp.normalized), ec)) {
                    register_pe(tp.normalized, cr);
                } else {
                    // File not currently on disk: still register bare filename for IFEO if it has an exe extension.
                    std::wstring base = extract_basename(tp.normalized);
                    if (has_executable_extension(base)) {
                        ifeo_set.insert(base);
                    }
                    rep.warnings.push_back("[" + cr.doc.id + "] Target file not found on disk: " + tp.raw);
                }
                continue;
            }

            std::wstring root = tp.extract_scan_root();
            if (root.empty()) {
                rep.warnings.push_back(
                    "[" + cr.doc.id + "] Target pattern '" + tp.raw +
                    "' has no static directory root; it applies to 'bridle run' and spawned processes, not IFEO discovery.");
                continue;
            }

            std::error_code ec;
            if (!fs::exists(fs::path(root), ec)) {
                rep.warnings.push_back("[" + cr.doc.id + "] Target directory does not exist: " + wide_to_utf8(root));
                continue;
            }

            fs::recursive_directory_iterator it(fs::path(root), fs::directory_options::skip_permission_denied, ec);
            fs::recursive_directory_iterator end;
            for (; it != end; it.increment(ec)) {
                if (ec) {
                    ec.clear();
                    continue;
                }
                std::error_code fec;
                if (!it->is_regular_file(fec)) continue;
                std::wstring p = it->path().wstring();
                if (!has_executable_extension(p)) continue;
                register_pe(p, cr);
            }
        }
    }

    rep.unique_ifeo_names.assign(ifeo_set.begin(), ifeo_set.end());
    return rep;
}

bool RuleSet::compile_policy_for_exe(
    const std::wstring& target_full_path,
    const std::wstring& bridle_exe_path,
    const std::wstring& hook64_dll_path,
    const std::wstring& hook32_dll_path,
    const std::wstring& stats_dir,
    PolicyData& out_policy,
    std::vector<std::string>& out_matched_ids,
    bool force_all_rules) const {

    out_policy = PolicyData{};
    out_matched_ids.clear();

    std::wstring norm_target = expand_short_path_best_effort(normalize_dos_path(target_full_path));

    for (const auto& cr : rules_) {
        if (!cr.doc.enabled) continue;
        bool matched = force_all_rules ? true : cr.matches_target(norm_target);
        if (!matched) continue;
        out_matched_ids.push_back(cr.doc.id);
        merge_policy_restrictions(out_policy, cr.restrictions);
    }

    if (out_matched_ids.empty() || !out_policy.has_any_restriction()) {
        return false;
    }

    std::string label = out_matched_ids[0];
    if (out_matched_ids.size() > 1) {
        label += "+" + std::to_string(out_matched_ids.size() - 1);
    }
    out_policy.rule_label = utf8_to_wide(label);
    out_policy.bridle_exe_path = bridle_exe_path;
    out_policy.hook64_dll_path = hook64_dll_path;
    out_policy.hook32_dll_path = hook32_dll_path;
    out_policy.stats_file_path =
        (fs::path(stats_dir) / (sanitize_filename(utf8_to_wide(out_matched_ids[0])) + L".json")).wstring();
    return true;
}

std::vector<RuleStats> load_stats(const std::wstring& stats_dir, const std::wstring& filter_rule) {
    std::vector<RuleStats> result;
    std::error_code ec;
    if (!fs::exists(fs::path(stats_dir), ec)) return result;

    std::wstring wanted = filter_rule.empty() ? L"" : sanitize_filename(filter_rule);
    for (const auto& entry : fs::directory_iterator(fs::path(stats_dir), ec)) {
        if (!entry.is_regular_file() || to_lower_copy(entry.path().extension().wstring()) != L".json") continue;
        std::wstring stem = to_lower_copy(entry.path().stem().wstring());
        if (!wanted.empty() && stem != wanted) continue;

        std::string raw;
        if (!read_utf8_file(entry.path().wstring(), raw)) continue;
        try {
            auto root = json::parse(raw);
            RuleStats rs;
            if (const auto* r = root.get("rule"); r && r->is_string()) rs.rule = r->as_string();
            else rs.rule = wide_to_utf8(stem);
            if (const auto* t = root.get("total_blocked"); t && t->is_int()) {
                rs.total_blocked = static_cast<uint64_t>(t->as_int() > 0 ? t->as_int() : 0);
            }
            if (const auto* arr = root.get("events"); arr && arr->is_array()) {
                for (const auto& item : arr->as_array()) {
                    const auto* k = item.get("kind");
                    const auto* p = item.get("proc");
                    const auto* tg = item.get("target");
                    const auto* c = item.get("count");
                    const auto* ts = item.get("last_ms");
                    if (k && k->is_string() && tg && tg->is_string() && c && c->is_int()) {
                        rs.events.push_back(StatEvent{
                            k->as_string(),
                            (p && p->is_string()) ? p->as_string() : "",
                            tg->as_string(),
                            static_cast<uint64_t>(c->as_int() > 0 ? c->as_int() : 0),
                            (ts && ts->is_int()) ? ts->as_int() : 0
                        });
                    }
                }
            }
            std::sort(rs.events.begin(), rs.events.end(),
                      [](const StatEvent& a, const StatEvent& b) { return a.count > b.count; });
            result.push_back(std::move(rs));
        } catch (...) {
        }
    }
    std::sort(result.begin(), result.end(),
              [](const RuleStats& a, const RuleStats& b) { return a.total_blocked > b.total_blocked; });
    return result;
}

bool clear_stats(const std::wstring& stats_dir, const std::wstring& filter_rule) {
    std::error_code ec;
    if (!fs::exists(fs::path(stats_dir), ec)) return true;
    if (!filter_rule.empty()) {
        fs::path p = fs::path(stats_dir) / (sanitize_filename(filter_rule) + L".json");
        fs::remove(p, ec);
        return !ec;
    }
    for (const auto& entry : fs::directory_iterator(fs::path(stats_dir), ec)) {
        if (entry.is_regular_file() && to_lower_copy(entry.path().extension().wstring()) == L".json") {
            fs::remove(entry.path(), ec);
        }
    }
    return true;
}

} // namespace bridle::cli
