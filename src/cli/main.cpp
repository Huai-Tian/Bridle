#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "cli/ifeo.hpp"
#include "cli/rule_engine.hpp"
#include "common/inject.hpp"
#include "common/mini_json.hpp"
#include "common/path_util.hpp"
#include "common/policy.hpp"

namespace fs = std::filesystem;

namespace {

void print_utf8(const std::string& s) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (hOut && GetConsoleMode(hOut, &mode)) {
        std::wstring w = bridle::utf8_to_wide(s);
        DWORD written = 0;
        WriteConsoleW(hOut, w.c_str(), static_cast<DWORD>(w.size()), &written, nullptr);
    } else if (hOut) {
        DWORD written = 0;
        WriteFile(hOut, s.data(), static_cast<DWORD>(s.size()), &written, nullptr);
    }
}

void print_err(const std::string& s) {
    HANDLE hErr = GetStdHandle(STD_ERROR_HANDLE);
    DWORD mode = 0;
    if (hErr && GetConsoleMode(hErr, &mode)) {
        std::wstring w = bridle::utf8_to_wide(s);
        DWORD written = 0;
        WriteConsoleW(hErr, w.c_str(), static_cast<DWORD>(w.size()), &written, nullptr);
    } else if (hErr) {
        DWORD written = 0;
        WriteFile(hErr, s.data(), static_cast<DWORD>(s.size()), &written, nullptr);
    }
}

std::wstring get_self_exe_path() {
    wchar_t buf[MAX_PATH * 2]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return (n > 0 && n < std::size(buf)) ? std::wstring(buf, n) : L"bridle.exe";
}

std::wstring quote_arg(const std::wstring& arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\"") == std::wstring::npos) {
        return arg;
    }
    std::wstring out = L"\"";
    size_t backslashes = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') {
            ++backslashes;
        } else if (c == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
            backslashes = 0;
        } else {
            out.append(backslashes, L'\\');
            out.push_back(c);
            backslashes = 0;
        }
    }
    out.append(backslashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}

std::wstring build_cmdline(const std::wstring& exe, const std::vector<std::wstring>& args) {
    std::wstring cmd = quote_arg(exe);
    for (const auto& a : args) {
        cmd.push_back(L' ');
        cmd += quote_arg(a);
    }
    return cmd;
}

std::wstring resolve_full_exe_path(const std::wstring& input) {
    if (fs::exists(fs::path(input))) {
        std::error_code ec;
        auto abs = fs::absolute(fs::path(input), ec);
        return ec ? input : abs.wstring();
    }
    wchar_t buf[MAX_PATH * 2]{};
    DWORD n = SearchPathW(nullptr, input.c_str(), L".exe", static_cast<DWORD>(std::size(buf)), buf, nullptr);
    if (n > 0 && n < std::size(buf)) {
        return std::wstring(buf, n);
    }
    return input;
}

std::string arch_str(bridle::PeArch a) {
    if (a == bridle::PeArch::X64) return "x64";
    if (a == bridle::PeArch::X86) return "x86";
    return "any";
}

int launch_target(
    const std::wstring& self_exe,
    const std::wstring& self_dir,
    const std::wstring& home_dir,
    const std::wstring& target_arg,
    const std::vector<std::wstring>& target_args,
    const std::wstring& explicit_rule,
    bool wait_for_exit,
    bool quiet) {

    std::wstring target_full = resolve_full_exe_path(target_arg);
    std::wstring hook64 = (fs::path(self_dir) / L"bridle_hook64.dll").wstring();
    std::wstring hook32 = (fs::path(self_dir) / L"bridle_hook32.dll").wstring();
    std::wstring rules_dir = bridle::cli::get_rules_dir(home_dir);
    std::wstring stats_dir = bridle::cli::get_stats_dir(home_dir);

    bridle::cli::RuleSet rs;
    std::vector<std::string> load_errs;
    if (!explicit_rule.empty()) {
        if (!rs.load_single(explicit_rule, rules_dir, load_errs)) {
            if (!quiet) {
                for (const auto& e : load_errs) print_err("Rule error: " + e + "\n");
            }
            return 1;
        }
    } else {
        rs.load_directory(rules_dir, load_errs);
    }

    bridle::PolicyData policy;
    std::vector<std::string> matched_ids;
    bool should_inject = rs.compile_policy_for_exe(
        target_full, self_exe, hook64, hook32, stats_dir,
        policy, matched_ids, /*force_all_rules=*/!explicit_rule.empty());

    std::vector<uint8_t> blob;
    if (should_inject) {
        bridle::PeInfo pe = bridle::inspect_pe_file(target_full);
        if (!pe.valid || pe.is_dll) {
            should_inject = false;
        } else if (pe.arch == bridle::PeArch::X64 && !fs::exists(fs::path(hook64))) {
            should_inject = false;
            if (!quiet) print_err("[Bridle] Missing bridle_hook64.dll; launching unmodified.\n");
        } else if (pe.arch == bridle::PeArch::X86 && !fs::exists(fs::path(hook32))) {
            should_inject = false;
            if (!quiet) print_err("[Bridle] Missing bridle_hook32.dll; launching unmodified.\n");
        } else {
            blob = bridle::serialize_policy_blob(policy);
        }
    }

    std::wstring cmdline = build_cmdline(target_full, target_args);
    std::vector<wchar_t> cmd_mut(cmdline.begin(), cmdline.end());
    cmd_mut.push_back(L'\0');

    auto env_block = bridle::inject::build_no_debug_heap_env();
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};

    BOOL created = CreateProcessW(
        target_full.c_str(),
        cmd_mut.data(),
        nullptr,
        nullptr,
        TRUE,
        DEBUG_ONLY_THIS_PROCESS | CREATE_UNICODE_ENVIRONMENT,
        env_block.empty() ? nullptr : env_block.data(),
        nullptr,
        &si,
        &pi);

    if (!created) {
        DWORD e = GetLastError();
        if (!quiet) {
            print_err("Failed to launch " + bridle::wide_to_utf8(target_full) +
                      " (Win32 error " + std::to_string(e) + ")\n");
        }
        return 1;
    }

    std::wstring inj_err;
    bool ok = bridle::inject::inject_debugged_process(
        pi.hProcess, pi.hThread, pi.dwProcessId,
        hook64, hook32, blob, should_inject, /*keep_suspended=*/false, &inj_err);
    if (!ok && !quiet) {
        print_err("[Bridle] Warning: " + bridle::wide_to_utf8(inj_err) + "\n");
    }

    DWORD exit_code = 0;
    if (wait_for_exit) {
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &exit_code);
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(exit_code);
}

int handle_inject_child(
    const std::wstring& self_dir,
    DWORD pid,
    DWORD tid,
    const std::wstring& shm_name,
    bool keep_suspended) {
    HANDLE hMap = OpenFileMappingW(FILE_MAP_READ, FALSE, shm_name.c_str());
    if (!hMap) return 1;
    const void* view = MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0);
    if (!view) {
        CloseHandle(hMap);
        return 1;
    }
    bridle::PolicyBlobHeader hdr{};
    std::memcpy(&hdr, view, sizeof(hdr));
    if (hdr.magic != bridle::kPolicyBlobMagic || hdr.version != bridle::kPolicyBlobVersion ||
        hdr.total_bytes < sizeof(hdr) || hdr.total_bytes > 16u * 1024u * 1024u) {
        UnmapViewOfFile(view);
        CloseHandle(hMap);
        return 2;
    }
    std::vector<uint8_t> blob(hdr.total_bytes);
    std::memcpy(blob.data(), view, hdr.total_bytes);
    UnmapViewOfFile(view);
    CloseHandle(hMap);

    std::wstring hook64 = (fs::path(self_dir) / L"bridle_hook64.dll").wstring();
    bool ok = bridle::inject::inject_suspended_same_arch_child(pid, tid, hook64, blob, keep_suspended);
    return ok ? 0 : 3;
}

bridle::json::Array str_vec_to_json(const std::vector<std::string>& v) {
    bridle::json::Array a;
    a.reserve(v.size());
    for (const auto& s : v) a.emplace_back(s);
    return a;
}

bridle::json::Array wstr_vec_to_json(const std::vector<std::wstring>& v) {
    bridle::json::Array a;
    a.reserve(v.size());
    for (const auto& s : v) a.emplace_back(bridle::wide_to_utf8(s));
    return a;
}

bridle::json::Array stats_to_json(const std::vector<bridle::cli::RuleStats>& all) {
    bridle::json::Array arr;
    for (const auto& rs : all) {
        bridle::json::Object obj;
        obj["rule"] = rs.rule;
        obj["total_blocked"] = static_cast<int64_t>(rs.total_blocked);
        bridle::json::Array evs;
        for (const auto& ev : rs.events) {
            bridle::json::Object eo;
            eo["kind"] = ev.kind;
            eo["proc"] = ev.proc;
            eo["target"] = ev.target;
            eo["count"] = static_cast<int64_t>(ev.count);
            eo["last_ms"] = ev.last_ms;
            evs.emplace_back(std::move(eo));
        }
        obj["events"] = std::move(evs);
        arr.emplace_back(std::move(obj));
    }
    return arr;
}

void print_usage() {
    print_utf8(
        "Bridle v0.2.0 - Rule-Driven Windows Privacy Boundary (x64 + x86)\n\n"
        "Usage:\n"
        "  bridle status [--json]                                Show full rules, IFEO diff, and stats summary\n"
        "  bridle apply [--dry-run]                              Sync IFEO triggers with rules/*.json\n"
        "  bridle reset                                          Remove all IFEO triggers created by Bridle\n"
        "  bridle validate [<file.json>] [--json]                Validate rules, regexes, and target PEs\n"
        "  bridle explain <exe> [--fs <p>] [--proc <n>] [--reg <k>] [--json]\n"
        "                                                        Simulate rule matching for an executable\n"
        "  bridle run [--rule <file.json>] [--wait] <exe> [args...]\n"
        "                                                        Launch an executable directly under rules\n"
        "  bridle stats [<rule_id>] [--clear] [--json]           Show or clear interception statistics\n"
        "  bridle --version\n\n"
        "Rules live in <bridle.exe dir>\\rules\\*.json (override root with BRIDLE_HOME).\n");
}

} // namespace

std::wstring get_launcher_exe_path(const std::wstring& self_exe, const std::wstring& self_dir) {
    fs::path w_path = fs::path(self_dir) / L"bridlew.exe";
    std::error_code ec;
    if (fs::exists(w_path, ec)) return w_path.wstring();
    return self_exe;
}

int bridle_entry(int argc, wchar_t* argv[]) {
    std::wstring self_exe = get_self_exe_path();
    std::wstring self_dir = fs::path(self_exe).parent_path().wstring();
    std::wstring launcher_exe = get_launcher_exe_path(self_exe, self_dir);
    std::wstring home_dir = bridle::cli::get_home_dir(self_dir);
    std::wstring rules_dir = bridle::cli::get_rules_dir(home_dir);
    std::wstring stats_dir = bridle::cli::get_stats_dir(home_dir);

    if (argc < 2) {
        print_usage();
        return 0;
    }

    // Internal entries bypass --json flag stripping so original target args stay untouched.
    std::wstring first = argv[1];
    if (first == L"--ifeo-launch") {
        if (argc < 3) return 1;
        std::wstring target = argv[2];
        std::vector<std::wstring> rest;
        for (int i = 3; i < argc; ++i) rest.emplace_back(argv[i]);
        return launch_target(launcher_exe, self_dir, home_dir, target, rest, L"", /*wait=*/false, /*quiet=*/true);
    }
    if (first == L"--inject-child") {
        if (argc < 6) return 1;
        DWORD pid = static_cast<DWORD>(_wtoi(argv[2]));
        DWORD tid = static_cast<DWORD>(_wtoi(argv[3]));
        std::wstring shm = argv[4];
        bool keep_susp = (std::wstring(argv[5]) == L"1");
        return handle_inject_child(self_dir, pid, tid, shm, keep_susp);
    }

    // Parse optional global --json flag (except after `run` where args belong to the target).
    bool json_mode = false;
    std::vector<std::wstring> args;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        bool in_run = !args.empty() && args[0] == L"run";
        if (!in_run && a == L"--json") {
            json_mode = true;
        } else {
            args.push_back(std::move(a));
        }
    }
    if (args.empty()) {
        print_usage();
        return 0;
    }

    std::wstring cmd = args[0];

    if (cmd == L"--version" || cmd == L"-v") {
        if (json_mode) {
            bridle::json::Object o;
            o["version"] = "0.2.0";
            o["arch"] = "x64+x86";
            print_utf8(bridle::json::dump(bridle::json::Value(std::move(o)), 2) + "\n");
        } else {
            print_utf8("Bridle 0.2.0 (x64 + x86)\n");
        }
        return 0;
    }

    if (cmd == L"--help" || cmd == L"-h" || cmd == L"help") {
        print_usage();
        return 0;
    }

    if (cmd == L"status") {
        bridle::cli::RuleSet rs;
        std::vector<std::string> errs;
        rs.load_directory(rules_dir, errs);
        auto rep = rs.discover_targets();

        bridle::ifeo::ReconcilePlan plan;
        std::wstring ifeo_err;
        bridle::ifeo::reconcile(rep.unique_ifeo_names, launcher_exe, /*dry_run=*/true, plan, ifeo_err);

        auto all_stats = bridle::cli::load_stats(stats_dir, L"");
        std::wstring hook64 = (fs::path(self_dir) / L"bridle_hook64.dll").wstring();
        std::wstring hook32 = (fs::path(self_dir) / L"bridle_hook32.dll").wstring();

        size_t n64 = 0, n32 = 0;
        for (const auto& ex : rep.executables) {
            if (ex.arch == bridle::PeArch::X64) ++n64;
            else if (ex.arch == bridle::PeArch::X86) ++n32;
        }

        if (json_mode) {
            bridle::json::Object root;
            root["ok"] = errs.empty();
            root["version"] = "0.2.0";
            root["home_dir"] = bridle::wide_to_utf8(home_dir);
            root["rules_dir"] = bridle::wide_to_utf8(rules_dir);
            root["stats_dir"] = bridle::wide_to_utf8(stats_dir);
            root["hook64_present"] = fs::exists(fs::path(hook64));
            root["hook32_present"] = fs::exists(fs::path(hook32));
            root["errors"] = str_vec_to_json(errs);

            bridle::json::Array rules_arr;
            for (const auto& cr : rs.rules()) {
                bridle::json::Object ro;
                ro["id"] = cr.doc.id;
                ro["file_path"] = bridle::wide_to_utf8(cr.doc.file_path);
                ro["name"] = cr.doc.name;
                ro["enabled"] = cr.doc.enabled;
                ro["has_targets"] = cr.has_targets();
                ro["extends"] = str_vec_to_json(cr.doc.extends);
                ro["target_include"] = str_vec_to_json(cr.doc.target_include);
                ro["target_exclude"] = str_vec_to_json(cr.doc.target_exclude);
                auto opt_mode = [](const std::optional<uint32_t>& m) -> bridle::json::Value {
                    if (!m.has_value()) return bridle::json::Value(nullptr);
                    return bridle::json::Value(*m == bridle::kListModeWhitelist ? "whitelist" : "blacklist");
                };
                ro["fs_mode"] = opt_mode(cr.doc.fs_mode);
                ro["fs_hide"] = str_vec_to_json(cr.doc.fs_hide);
                ro["fs_allow"] = str_vec_to_json(cr.doc.fs_allow);
                ro["proc_mode"] = opt_mode(cr.doc.proc_mode);
                ro["proc_hide"] = str_vec_to_json(cr.doc.proc_hide);
                ro["proc_allow"] = str_vec_to_json(cr.doc.proc_allow);
                ro["reg_mode"] = opt_mode(cr.doc.reg_mode);
                ro["reg_hide"] = str_vec_to_json(cr.doc.reg_hide);
                ro["reg_allow"] = str_vec_to_json(cr.doc.reg_allow);
                ro["reg_fake_machine_guid"] = cr.doc.reg_fake_machine_guid;
                ro["reg_fake_product_id"] = cr.doc.reg_fake_product_id;
                ro["fp_volume_serial"] = cr.doc.fp_fake_volume_serial;
                ro["fp_computer_name"] = cr.doc.fp_fake_computer_name;
                ro["net_hide_adapters"] = str_vec_to_json(cr.doc.net_hide_adapters);
                bridle::json::Array ports_arr;
                for (uint32_t p : cr.doc.net_hide_ports) ports_arr.emplace_back(static_cast<int64_t>(p));
                ro["net_hide_ports"] = std::move(ports_arr);
                auto opt_bool = [](const std::optional<bool>& o) -> bridle::json::Value {
                    return o.has_value() ? bridle::json::Value(*o) : bridle::json::Value(nullptr);
                };
                ro["net_mask_mac"] = opt_bool(cr.doc.net_mask_mac);
                ro["net_fake_mac"] = cr.doc.net_fake_mac;
                ro["net_hide_arp"] = opt_bool(cr.doc.net_hide_arp);
                ro["net_hide_lan"] = opt_bool(cr.doc.net_hide_lan);
                ro["net_hide_proxy"] = opt_bool(cr.doc.net_hide_proxy);
                rules_arr.emplace_back(std::move(ro));
            }
            root["rules"] = std::move(rules_arr);

            bridle::json::Object disc;
            disc["total"] = static_cast<int64_t>(rep.executables.size());
            disc["x64"] = static_cast<int64_t>(n64);
            disc["x86"] = static_cast<int64_t>(n32);
            disc["warnings"] = str_vec_to_json(rep.warnings);
            bridle::json::Array items;
            for (const auto& ex : rep.executables) {
                bridle::json::Object eo;
                eo["path"] = bridle::wide_to_utf8(ex.full_path);
                eo["basename"] = bridle::wide_to_utf8(ex.basename_lower);
                eo["arch"] = arch_str(ex.arch);
                eo["rule_id"] = ex.rule_id;
                items.emplace_back(std::move(eo));
            }
            disc["items"] = std::move(items);
            root["discovered"] = std::move(disc);

            bridle::json::Object ifeo_obj;
            ifeo_obj["to_add"] = wstr_vec_to_json(plan.to_add);
            ifeo_obj["to_remove"] = wstr_vec_to_json(plan.to_remove);
            ifeo_obj["unchanged"] = wstr_vec_to_json(plan.unchanged);
            ifeo_obj["conflicts"] = wstr_vec_to_json(plan.conflicts);
            root["ifeo"] = std::move(ifeo_obj);

            root["stats"] = stats_to_json(all_stats);
            print_utf8(bridle::json::dump(bridle::json::Value(std::move(root)), 2) + "\n");
            return 0;
        }

        print_utf8("Bridle 0.2.0 | Rules: " + std::to_string(rs.rules().size()) +
                   " | Targets: " + std::to_string(rep.executables.size()) +
                   " (" + std::to_string(n64) + " x64, " + std::to_string(n32) + " x86)" +
                   " | IFEO pending: +" + std::to_string(plan.to_add.size()) +
                   " / -" + std::to_string(plan.to_remove.size()) +
                   " (active: " + std::to_string(plan.unchanged.size()) + ")\n");
        for (const auto& e : errs) print_err("ERROR: " + e + "\n");
        return errs.empty() ? 0 : 1;
    }

    if (cmd == L"validate") {
        bridle::cli::RuleSet rs;
        std::vector<std::string> errs;
        bool ok = false;
        if (args.size() >= 2) {
            ok = rs.load_single(args[1], rules_dir, errs);
        } else {
            ok = rs.load_directory(rules_dir, errs);
        }

        if (json_mode) {
            auto rep = ok ? rs.discover_targets() : bridle::cli::DiscoveryReport{};
            size_t n64 = 0, n32 = 0;
            for (const auto& ex : rep.executables) {
                if (ex.arch == bridle::PeArch::X64) ++n64;
                else if (ex.arch == bridle::PeArch::X86) ++n32;
            }
            bridle::json::Object root;
            root["ok"] = ok;
            root["errors"] = str_vec_to_json(errs);
            root["warnings"] = str_vec_to_json(rep.warnings);
            root["rules_count"] = static_cast<int64_t>(rs.rules().size());
            root["x64"] = static_cast<int64_t>(n64);
            root["x86"] = static_cast<int64_t>(n32);
            root["ifeo_count"] = static_cast<int64_t>(rep.unique_ifeo_names.size());
            print_utf8(bridle::json::dump(bridle::json::Value(std::move(root)), 2) + "\n");
            return ok ? 0 : 1;
        }

        for (const auto& e : errs) {
            print_err("ERROR: " + e + "\n");
        }
        if (!ok) return 1;

        auto rep = rs.discover_targets();
        print_utf8("Validated " + std::to_string(rs.rules().size()) + " rule(s) in " +
                   bridle::wide_to_utf8(rules_dir) + "\n");
        for (const auto& cr : rs.rules()) {
            print_utf8("  - " + cr.doc.id + " (" + cr.doc.name + ") [" +
                       (cr.doc.enabled ? "enabled" : "disabled") + "]" +
                       (cr.has_targets() ? "" : " [base-only]") + "\n");
        }
        size_t n64 = 0, n32 = 0;
        for (const auto& ex : rep.executables) {
            if (ex.arch == bridle::PeArch::X64) ++n64;
            else if (ex.arch == bridle::PeArch::X86) ++n32;
        }
        print_utf8("Discovered " + std::to_string(rep.executables.size()) + " target executable(s) (" +
                   std::to_string(n64) + " x64, " + std::to_string(n32) + " x86) -> " +
                   std::to_string(rep.unique_ifeo_names.size()) + " IFEO trigger(s):\n");
        for (const auto& ex : rep.executables) {
            print_utf8("  [" + arch_str(ex.arch) + "] (" + ex.rule_id + ") " +
                       bridle::wide_to_utf8(ex.full_path) + "\n");
        }
        for (const auto& w : rep.warnings) {
            print_err("WARN: " + w + "\n");
        }
        return 0;
    }

    if (cmd == L"apply") {
        bool dry_run = false;
        for (size_t i = 1; i < args.size(); ++i) {
            if (args[i] == L"--dry-run") dry_run = true;
        }

        bridle::cli::RuleSet rs;
        std::vector<std::string> errs;
        if (!rs.load_directory(rules_dir, errs)) {
            if (json_mode) {
                bridle::json::Object o;
                o["ok"] = false;
                o["errors"] = str_vec_to_json(errs);
                print_utf8(bridle::json::dump(bridle::json::Value(std::move(o)), 2) + "\n");
            } else {
                for (const auto& e : errs) print_err("ERROR: " + e + "\n");
            }
            return 1;
        }

        auto rep = rs.discover_targets();
        bridle::ifeo::ReconcilePlan plan;
        std::wstring err;
        bool ok = bridle::ifeo::reconcile(rep.unique_ifeo_names, launcher_exe, dry_run, plan, err);

        if (json_mode) {
            bridle::json::Object o;
            o["ok"] = ok;
            o["dry_run"] = dry_run;
            if (!ok) o["error"] = bridle::wide_to_utf8(err);
            o["to_add"] = wstr_vec_to_json(plan.to_add);
            o["to_remove"] = wstr_vec_to_json(plan.to_remove);
            o["unchanged"] = wstr_vec_to_json(plan.unchanged);
            o["conflicts"] = wstr_vec_to_json(plan.conflicts);
            o["warnings"] = str_vec_to_json(rep.warnings);
            print_utf8(bridle::json::dump(bridle::json::Value(std::move(o)), 2) + "\n");
            return ok ? 0 : 1;
        }

        for (const auto& w : rep.warnings) {
            print_err("WARN: " + w + "\n");
        }
        if (!ok) {
            print_err("IFEO sync failed: " + bridle::wide_to_utf8(err) + "\n");
            return 1;
        }

        print_utf8(std::string(dry_run ? "[DRY-RUN] " : "") + "IFEO reconcile summary:\n");
        print_utf8("  Add      (" + std::to_string(plan.to_add.size()) + "):");
        for (const auto& s : plan.to_add) print_utf8(" " + bridle::wide_to_utf8(s));
        print_utf8("\n  Remove   (" + std::to_string(plan.to_remove.size()) + "):");
        for (const auto& s : plan.to_remove) print_utf8(" " + bridle::wide_to_utf8(s));
        print_utf8("\n  Unchanged(" + std::to_string(plan.unchanged.size()) + ")\n");
        for (const auto& c : plan.conflicts) {
            print_err("CONFLICT (skipped): " + bridle::wide_to_utf8(c) + "\n");
        }
        return 0;
    }

    if (cmd == L"reset") {
        std::vector<std::wstring> removed;
        std::wstring err;
        bool ok = bridle::ifeo::reset_all(launcher_exe, removed, err);
        if (json_mode) {
            bridle::json::Object o;
            o["ok"] = ok;
            if (!ok) o["error"] = bridle::wide_to_utf8(err);
            o["removed"] = wstr_vec_to_json(removed);
            print_utf8(bridle::json::dump(bridle::json::Value(std::move(o)), 2) + "\n");
            return ok ? 0 : 1;
        }
        if (!ok) {
            print_err("IFEO reset failed: " + bridle::wide_to_utf8(err) + "\n");
            return 1;
        }
        if (removed.empty()) {
            print_utf8("No IFEO entries owned by this bridle.exe.\n");
        } else {
            print_utf8("Removed " + std::to_string(removed.size()) + " IFEO trigger(s):");
            for (const auto& s : removed) print_utf8(" " + bridle::wide_to_utf8(s));
            print_utf8("\n");
        }
        return 0;
    }

    if (cmd == L"explain") {
        if (args.size() < 2) {
            print_err("Usage: bridle explain <exe_path> [--fs <path>] [--proc <name>] [--reg <key>]\n");
            return 1;
        }
        std::wstring target = resolve_full_exe_path(args[1]);
        std::wstring test_fs, test_proc, test_reg, test_adapter;
        uint16_t test_port = 0;
        for (size_t i = 2; i < args.size(); ++i) {
            const auto& a = args[i];
            if (a == L"--fs" && i + 1 < args.size()) test_fs = args[++i];
            else if (a == L"--proc" && i + 1 < args.size()) test_proc = args[++i];
            else if (a == L"--reg" && i + 1 < args.size()) test_reg = args[++i];
            else if (a == L"--adapter" && i + 1 < args.size()) test_adapter = args[++i];
            else if (a == L"--port" && i + 1 < args.size()) test_port = static_cast<uint16_t>(_wtoi(args[++i].c_str()));
        }

        bridle::cli::RuleSet rs;
        std::vector<std::string> errs;
        if (!rs.load_directory(rules_dir, errs)) {
            if (json_mode) {
                bridle::json::Object o;
                o["ok"] = false;
                o["errors"] = str_vec_to_json(errs);
                print_utf8(bridle::json::dump(bridle::json::Value(std::move(o)), 2) + "\n");
            } else {
                for (const auto& e : errs) print_err("ERROR: " + e + "\n");
            }
            return 1;
        }

        std::wstring hook64 = (fs::path(self_dir) / L"bridle_hook64.dll").wstring();
        std::wstring hook32 = (fs::path(self_dir) / L"bridle_hook32.dll").wstring();
        bridle::PolicyData policy;
        std::vector<std::string> matched;
        bool active = rs.compile_policy_for_exe(target, self_exe, hook64, hook32, stats_dir, policy, matched);

        bridle::FilterEngine fe;
        if (active) fe.compile(policy);

        if (json_mode) {
            bridle::json::Object o;
            o["ok"] = true;
            o["target"] = bridle::wide_to_utf8(target);
            o["matched_rules"] = str_vec_to_json(matched);
            o["active"] = active;
            if (!test_fs.empty()) {
                std::wstring np = bridle::expand_short_path_best_effort(
                    bridle::normalize_dos_path(bridle::expand_env_vars(test_fs)));
                o["fs_norm"] = bridle::wide_to_utf8(np);
                o["fs_hidden"] = active && fe.is_path_hidden(np);
            }
            if (!test_proc.empty()) {
                std::wstring np = bridle::to_lower_copy(test_proc);
                o["proc_norm"] = bridle::wide_to_utf8(np);
                o["proc_hidden"] = active && fe.is_process_hidden(np);
            }
            if (!test_reg.empty()) {
                std::wstring nr = bridle::normalize_reg_path(bridle::expand_env_vars(test_reg));
                o["reg_norm"] = bridle::wide_to_utf8(nr);
                o["reg_hidden"] = active && fe.is_reg_hidden(nr);
            }
            if (!test_adapter.empty()) {
                std::wstring na = bridle::to_lower_copy(test_adapter);
                o["adapter_norm"] = bridle::wide_to_utf8(na);
                o["adapter_hidden"] = active && fe.is_adapter_hidden(na);
            }
            if (test_port != 0) {
                o["port"] = static_cast<int64_t>(test_port);
                o["port_hidden"] = active && fe.is_port_hidden(test_port);
            }
            print_utf8(bridle::json::dump(bridle::json::Value(std::move(o)), 2) + "\n");
            return 0;
        }

        print_utf8("Target: " + bridle::wide_to_utf8(target) + "\n");
        if (matched.empty()) {
            print_utf8("Matched rules: none (will launch unmodified)\n");
            return 0;
        }
        print_utf8("Matched rules:");
        for (const auto& id : matched) print_utf8(" " + id);
        print_utf8("\nActive restrictions: " + std::string(active ? "yes" : "none") + "\n");

        if (!test_fs.empty()) {
            std::wstring np = bridle::expand_short_path_best_effort(
                bridle::normalize_dos_path(bridle::expand_env_vars(test_fs)));
            print_utf8("  FS   '" + bridle::wide_to_utf8(np) + "' -> " +
                       (fe.is_path_hidden(np) ? "HIDDEN" : "VISIBLE") + "\n");
        }
        if (!test_proc.empty()) {
            std::wstring np = bridle::to_lower_copy(test_proc);
            print_utf8("  PROC '" + bridle::wide_to_utf8(np) + "' -> " +
                       (fe.is_process_hidden(np) ? "HIDDEN" : "VISIBLE") + "\n");
        }
        if (!test_reg.empty()) {
            std::wstring nr = bridle::normalize_reg_path(bridle::expand_env_vars(test_reg));
            print_utf8("  REG  '" + bridle::wide_to_utf8(nr) + "' -> " +
                       (fe.is_reg_hidden(nr) ? "HIDDEN" : "VISIBLE") + "\n");
        }
        if (!test_adapter.empty()) {
            std::wstring na = bridle::to_lower_copy(test_adapter);
            print_utf8("  ADPT '" + bridle::wide_to_utf8(na) + "' -> " +
                       (fe.is_adapter_hidden(na) ? "HIDDEN" : "VISIBLE") + "\n");
        }
        if (test_port != 0) {
            print_utf8("  PORT " + std::to_string(test_port) + " -> " +
                       (fe.is_port_hidden(test_port) ? "HIDDEN" : "VISIBLE") + "\n");
        }
        return 0;
    }

    if (cmd == L"run") {
        std::wstring rule_file;
        bool wait_exit = false;
        size_t idx = 1;
        while (idx < args.size()) {
            const auto& a = args[idx];
            if (a == L"--rule" && idx + 1 < args.size()) {
                rule_file = args[++idx];
            } else if (a == L"--wait") {
                wait_exit = true;
            } else if (a == L"--") {
                ++idx;
                break;
            } else if (!a.empty() && a[0] == L'-') {
                print_err("Unknown option for run: " + bridle::wide_to_utf8(a) + "\n");
                return 1;
            } else {
                break;
            }
            ++idx;
        }
        if (idx >= args.size()) {
            print_err("Missing target executable for 'bridle run'\n");
            return 1;
        }
        std::wstring target = args[idx++];
        std::vector<std::wstring> rest;
        for (; idx < args.size(); ++idx) rest.emplace_back(args[idx]);
        return launch_target(launcher_exe, self_dir, home_dir, target, rest, rule_file, wait_exit, /*quiet=*/false);
    }

    if (cmd == L"stats") {
        std::wstring filter_rule;
        bool do_clear = false;
        for (size_t i = 1; i < args.size(); ++i) {
            const auto& a = args[i];
            if (a == L"--clear") do_clear = true;
            else if (!a.empty() && a[0] != L'-') filter_rule = a;
        }
        if (do_clear) {
            bridle::cli::clear_stats(stats_dir, filter_rule);
            if (json_mode) {
                bridle::json::Object o;
                o["ok"] = true;
                o["cleared"] = true;
                print_utf8(bridle::json::dump(bridle::json::Value(std::move(o)), 2) + "\n");
            } else {
                print_utf8("Cleared stats" + (filter_rule.empty() ? "" : (" for " + bridle::wide_to_utf8(filter_rule))) + ".\n");
            }
            return 0;
        }
        auto all = bridle::cli::load_stats(stats_dir, filter_rule);
        if (json_mode) {
            bridle::json::Object o;
            o["ok"] = true;
            o["stats"] = stats_to_json(all);
            print_utf8(bridle::json::dump(bridle::json::Value(std::move(o)), 2) + "\n");
            return 0;
        }
        if (all.empty()) {
            print_utf8("No blocked events recorded yet.\n");
            return 0;
        }
        for (const auto& rs : all) {
            print_utf8("[" + rs.rule + "] total blocked: " + std::to_string(rs.total_blocked) + "\n");
            for (const auto& ev : rs.events) {
                if (ev.kind == "warn" && ev.target == "hook_removed") {
                    print_utf8("  [WARN] 目标进程 " + ev.proc + " 的 HOOK 被摘除\n");
                } else {
                    print_utf8("  (" + ev.kind + ") [" + ev.proc + "] x" + std::to_string(ev.count) +
                               "  " + ev.target + "\n");
                }
            }
        }
        return 0;
    }

    print_err("Unknown command: " + bridle::wide_to_utf8(cmd) + "\n");
    print_usage();
    return 1;
}

#ifdef BRIDLE_WINDOWLESS
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;
    int rc = bridle_entry(argc, argv);
    LocalFree(argv);
    return rc;
}
#else
int wmain(int argc, wchar_t* argv[]) {
    return bridle_entry(argc, argv);
}
#endif
