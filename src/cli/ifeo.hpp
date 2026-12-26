#pragma once

#include <string>
#include <utility>
#include <vector>

namespace bridle::ifeo {

struct ReconcilePlan {
    std::vector<std::wstring> to_add;
    std::vector<std::wstring> to_remove;
    std::vector<std::wstring> unchanged;
    std::vector<std::wstring> conflicts; // Existing IFEO Debugger owned by another tool
};

std::vector<std::pair<std::wstring, std::wstring>> list_managed(const std::wstring& bridle_exe_path);

bool reconcile(
    const std::vector<std::wstring>& desired_exe_names,
    const std::wstring& bridle_exe_path,
    bool dry_run,
    ReconcilePlan& plan_out,
    std::wstring& err_out);

bool reset_all(
    const std::wstring& bridle_exe_path,
    std::vector<std::wstring>& removed_out,
    std::wstring& err_out);

} // namespace bridle::ifeo
