#pragma once

#include <windows.h>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>

#include "common/mini_json.hpp"
#include "common/path_util.hpp"

namespace bridle::hook {

struct AuditCounter {
    std::string kind;   // "fs", "proc", "reg"
    std::string proc;   // exact executable basename that triggered the block
    std::string target; // normalized path / process / reg key
    uint64_t count{0};
    int64_t last_ms{0};
};

// Lightweight in-memory aggregator: records ONLY when an interception occurs,
// and flushes atomically to stats/<rule>.json once on process exit.
class AuditLog {
public:
    void init(const std::wstring& rule_label, const std::wstring& self_proc, const std::wstring& stats_path) {
        std::lock_guard<std::mutex> lk(mu_);
        rule_label_ = wide_to_utf8(rule_label);
        self_proc_ = wide_to_utf8(self_proc);
        stats_path_ = stats_path;
        enabled_ = !stats_path_.empty();
    }

    void record(const char* kind, std::wstring_view target) {
        if (!enabled_) return;
        std::string t = wide_to_utf8(target);
        std::string key = std::string(kind) + "|" + self_proc_ + "|" + t;
        int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::system_clock::now().time_since_epoch())
                             .count();
        std::lock_guard<std::mutex> lk(mu_);
        auto it = counts_.find(key);
        if (it == counts_.end()) {
            if (counts_.size() >= 4096) return;
            counts_.emplace(std::move(key), AuditCounter{kind, self_proc_, std::move(t), 1, now_ms});
        } else {
            it->second.count += 1;
            it->second.last_ms = now_ms;
        }
    }

    void flush() {
        std::unordered_map<std::string, AuditCounter> snap;
        std::wstring path;
        std::string rule_label;
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (!enabled_ || counts_.empty()) return;
            snap.swap(counts_);
            path = stats_path_;
            rule_label = rule_label_;
        }

        // Cross-process mutex keyed by normalized stats path hash
        size_t h = std::hash<std::wstring>{}(to_lower_copy(path));
        std::wstring mutex_name = L"Local\\BridleStats_" + std::to_wstring(h);
        HANDLE hMutex = CreateMutexW(nullptr, FALSE, mutex_name.c_str());
        if (hMutex) WaitForSingleObject(hMutex, 3000);

        try {
            std::unordered_map<std::string, AuditCounter> merged = std::move(snap);

            std::ifstream in(std::filesystem::path(path), std::ios::binary);
            if (in) {
                std::ostringstream ss;
                ss << in.rdbuf();
                in.close();
                auto root = json::parse(ss.str());
                if (const auto* arr = root.get("events"); arr && arr->is_array()) {
                    for (const auto& item : arr->as_array()) {
                        const auto* k = item.get("kind");
                        const auto* p = item.get("proc");
                        const auto* tg = item.get("target");
                        const auto* c = item.get("count");
                        const auto* ts = item.get("last_ms");
                        if (!k || !k->is_string() || !tg || !tg->is_string() || !c || !c->is_int()) continue;
                        std::string proc_str = (p && p->is_string()) ? p->as_string() : "";
                        std::string key = k->as_string() + "|" + proc_str + "|" + tg->as_string();
                        uint64_t cnt = static_cast<uint64_t>(c->as_int() > 0 ? c->as_int() : 0);
                        int64_t last = (ts && ts->is_int()) ? ts->as_int() : 0;
                        auto it = merged.find(key);
                        if (it == merged.end()) {
                            merged.emplace(std::move(key), AuditCounter{k->as_string(), std::move(proc_str), tg->as_string(), cnt, last});
                        } else {
                            it->second.count += cnt;
                            if (last > it->second.last_ms) it->second.last_ms = last;
                        }
                    }
                }
            }

            uint64_t total = 0;
            json::Array events;
            events.reserve(merged.size());
            for (const auto& [_, rec] : merged) {
                total += rec.count;
                json::Object obj;
                obj["kind"] = rec.kind;
                obj["proc"] = rec.proc;
                obj["target"] = rec.target;
                obj["count"] = static_cast<int64_t>(rec.count);
                obj["last_ms"] = rec.last_ms;
                events.emplace_back(std::move(obj));
            }

            json::Object root;
            root["rule"] = rule_label;
            root["total_blocked"] = static_cast<int64_t>(total);
            root["events"] = std::move(events);

            std::filesystem::path p(path);
            std::error_code ec;
            if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
            std::filesystem::path tmp = p;
            tmp += L".tmp." + std::to_wstring(GetCurrentProcessId());
            {
                std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
                if (out) {
                    std::string dumped = json::dump(json::Value(std::move(root)), 2);
                    out.write(dumped.data(), static_cast<std::streamsize>(dumped.size()));
                }
            }
            MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        } catch (...) {
        }

        if (hMutex) {
            ReleaseMutex(hMutex);
            CloseHandle(hMutex);
        }
    }

private:
    std::mutex mu_;
    bool enabled_{false};
    std::string rule_label_;
    std::string self_proc_;
    std::wstring stats_path_;
    std::unordered_map<std::string, AuditCounter> counts_;
};

} // namespace bridle::hook
