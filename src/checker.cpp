#include "allow2/checker.hpp"

#include <algorithm>
#include <limits>

namespace allow2 {

int CheckerUtils::minimumRemaining(const CheckResult& result) {
    if (result.activities.empty()) {
        return 0;
    }

    int min_remaining = std::numeric_limits<int>::max();

    for (const auto& activity : result.activities) {
        if (!activity.allowed) {
            return 0;
        }
        min_remaining = std::min(min_remaining, activity.remaining);
    }

    return min_remaining;
}

bool CheckerUtils::isScreenTimeBlocked(const CheckResult& result) {
    for (const auto& activity : result.activities) {
        if (activity.id == SCREEN_TIME_ACTIVITY_ID) {
            return !activity.allowed;
        }
    }
    return false;
}

bool CheckerUtils::isFullyBlocked(const CheckResult& result) {
    if (result.activities.empty()) {
        return false;
    }

    for (const auto& activity : result.activities) {
        if (activity.allowed) {
            return false;
        }
    }

    return true;
}

} // namespace allow2
