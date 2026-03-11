#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <optional>

namespace allow2 {

// ── Enumerations ─────────────────────────────────────────────────

enum class Environment {
    Production,
    Staging,
    Sandbox
};

enum class PairingMethod {
    QRCode,
    PINCode
};

enum class FeedbackCategory {
    Bypass,
    MissingFeature,
    NotWorking,
    Question,
    Other
};

enum class WarningLevel {
    None,
    FifteenMinutes,
    FiveMinutes,
    OneMinute,
    ThirtySeconds,
    TenSeconds,
    Blocked
};

// ── Data Models ──────────────────────────────────────────────────

struct Child {
    uint64_t id = 0;
    std::string name;
    std::string pin_hash;
    std::string pin_salt;
    std::string avatar_url;
    uint64_t linked_account_id = 0;
    bool has_account = false;
};

struct ActivityResult {
    uint64_t id = 0;
    std::string name;
    bool allowed = true;
    bool banned = false;
    int remaining = 0;         // seconds remaining, 0 = exhausted
    int64_t expires = 0;       // unix timestamp when current period expires
    bool timeblock_allowed = true;
};

struct CheckResult {
    bool allowed = true;
    std::vector<ActivityResult> activities;
    std::string day_type_today;
    std::string day_type_tomorrow;
    int64_t timestamp = 0;
};

struct ActivityCheck {
    uint64_t id = 0;
    bool log = true;           // whether to log usage for this activity
};

struct PairingSession {
    std::string session_id;
    std::string qr_code_data;
    std::string web_pairing_url;
    std::string pin_code;
};

struct PairingStatus {
    bool completed = false;
    uint64_t user_id = 0;
    uint64_t pair_id = 0;
    std::string pair_token;
    std::vector<Child> children;
};

struct FeedbackThread {
    uint64_t id = 0;
    std::string category;
    std::string status;
    int64_t created_at = 0;
    std::string child_name;
    int message_count = 0;
};

struct DeviceContext {
    std::string device_name;
    std::string os_version;
    std::string app_version;
    std::string locale;
};

} // namespace allow2
