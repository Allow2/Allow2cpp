#pragma once

#include "allow2/models.hpp"

#include <string>

namespace allow2 {

/// Standalone utilities for feedback operations.
///
/// Most feedback logic lives in the Daemon. These helpers provide
/// category conversion and validation without requiring a Daemon instance.
class FeedbackUtils {
public:
    /// Convert a FeedbackCategory enum to the API string value.
    static std::string categoryToString(FeedbackCategory category);

    /// Parse an API string value to a FeedbackCategory.
    /// Returns std::nullopt for unrecognised values.
    static std::optional<FeedbackCategory> stringToCategory(const std::string& str);

    /// Convert a FeedbackCategory to a human-readable label.
    static std::string categoryLabel(FeedbackCategory category);

    /// Validate that a feedback message is non-empty and within limits.
    /// Returns true if valid.
    static bool validateMessage(const std::string& message, int max_length = 4096);
};

} // namespace allow2
