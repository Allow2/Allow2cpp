#include "allow2/feedback.hpp"

#include <unordered_map>

namespace allow2 {

std::string FeedbackUtils::categoryToString(FeedbackCategory category) {
    switch (category) {
        case FeedbackCategory::Bypass:         return "bypass";
        case FeedbackCategory::MissingFeature: return "missing_feature";
        case FeedbackCategory::NotWorking:     return "not_working";
        case FeedbackCategory::Question:       return "question";
        case FeedbackCategory::Other:          return "other";
    }
    return "other";
}

std::optional<FeedbackCategory> FeedbackUtils::stringToCategory(const std::string& str) {
    static const std::unordered_map<std::string, FeedbackCategory> map = {
        {"bypass",          FeedbackCategory::Bypass},
        {"missing_feature", FeedbackCategory::MissingFeature},
        {"not_working",     FeedbackCategory::NotWorking},
        {"question",        FeedbackCategory::Question},
        {"other",           FeedbackCategory::Other},
    };

    auto it = map.find(str);
    if (it != map.end()) {
        return it->second;
    }
    return std::nullopt;
}

std::string FeedbackUtils::categoryLabel(FeedbackCategory category) {
    switch (category) {
        case FeedbackCategory::Bypass:         return "Bypass / Circumvention report";
        case FeedbackCategory::MissingFeature: return "Missing Feature report";
        case FeedbackCategory::NotWorking:     return "Not Working report";
        case FeedbackCategory::Question:       return "Question";
        case FeedbackCategory::Other:          return "General feedback";
    }
    return "Feedback";
}

bool FeedbackUtils::validateMessage(const std::string& message, int max_length) {
    if (message.empty()) {
        return false;
    }
    if (max_length > 0 && static_cast<int>(message.size()) > max_length) {
        return false;
    }
    return true;
}

} // namespace allow2
