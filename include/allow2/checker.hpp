#pragma once

#include "allow2/models.hpp"

#include <string>
#include <cstdint>

namespace allow2 {

/// Standalone utilities for evaluating check results.
///
/// Most check logic lives in the Daemon. These helpers are exposed
/// for consumers who need to inspect results without a full Daemon.
class CheckerUtils {
public:
    /// Determine the minimum remaining seconds across all activities
    /// in a CheckResult. Returns 0 if any activity is blocked.
    static int minimumRemaining(const CheckResult& result);

    /// True if the screen-time activity (ID 8) is blocked.
    static bool isScreenTimeBlocked(const CheckResult& result);

    /// True if ALL activities in the result are blocked.
    static bool isFullyBlocked(const CheckResult& result);

    /// Screen Time activity ID constant.
    static constexpr uint64_t SCREEN_TIME_ACTIVITY_ID = 8;
};

} // namespace allow2
