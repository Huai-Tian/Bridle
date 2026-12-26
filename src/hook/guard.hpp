#pragma once

namespace bridle::hook {

class ReentrancyGuard {
public:
    ReentrancyGuard() noexcept { ++depth(); }
    ~ReentrancyGuard() noexcept { --depth(); }
    ReentrancyGuard(const ReentrancyGuard&) = delete;
    ReentrancyGuard& operator=(const ReentrancyGuard&) = delete;

    static bool active() noexcept { return depth() > 0; }

private:
    static int& depth() noexcept {
        thread_local int d = 0;
        return d;
    }
};

} // namespace bridle::hook
