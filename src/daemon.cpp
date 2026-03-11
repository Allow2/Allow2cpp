#include "allow2/daemon.hpp"

#include <allow2.h>

#include <cstring>
#include <stdexcept>
#include <chrono>

namespace allow2 {

// ── Conversion Helpers ───────────────────────────────────────────

static const char* env_to_string(Environment env) {
    switch (env) {
        case Environment::Production: return "production";
        case Environment::Staging:    return "staging";
        case Environment::Sandbox:    return "sandbox";
    }
    return "production";
}

static Child child_from_c(const allow2_child_t* c) {
    Child child;
    child.id = c->id;
    child.name = c->name ? c->name : "";
    child.pin_hash = c->pin_hash ? c->pin_hash : "";
    child.pin_salt = c->pin_salt ? c->pin_salt : "";
    child.avatar_url = c->avatar_url ? c->avatar_url : "";
    child.linked_account_id = c->linked_account_id;
    child.has_account = c->has_account != 0;
    return child;
}

static ActivityResult activity_result_from_c(const allow2_activity_result_t* a) {
    ActivityResult r;
    r.id = a->id;
    r.name = a->name ? a->name : "";
    r.allowed = a->allowed != 0;
    r.banned = a->banned != 0;
    r.remaining = a->remaining;
    r.expires = a->expires;
    r.timeblock_allowed = a->timeblock_allowed != 0;
    return r;
}

static CheckResult check_result_from_c(const allow2_check_result_t* cr) {
    CheckResult result;
    result.allowed = cr->allowed != 0;
    result.day_type_today = cr->day_type_today ? cr->day_type_today : "";
    result.day_type_tomorrow = cr->day_type_tomorrow ? cr->day_type_tomorrow : "";
    result.timestamp = cr->timestamp;

    for (int i = 0; i < cr->activity_count; ++i) {
        result.activities.push_back(activity_result_from_c(&cr->activities[i]));
    }

    return result;
}

// ── HTTP Trampoline ──────────────────────────────────────────────
//
// Bridges the C function pointer callback to the C++ std::function.
// The Daemon pointer is passed through user_data.
static int http_trampoline(const char* url,
                           const char* json_body,
                           allow2_http_response_t* response,
                           void* user_data) {
    auto* daemon = static_cast<Daemon*>(user_data);
    if (!daemon || !daemon->http_fn_) {
        return -1;
    }

    std::string resp_body;
    int status_code = 0;

    int err = daemon->http_fn_(
        url ? url : "",
        json_body ? json_body : "",
        status_code,
        resp_body
    );

    if (err != 0) {
        return err;
    }

    // Copy response data into the C struct.
    // The C library is responsible for freeing response->body.
    response->status_code = status_code;
    response->body = static_cast<char*>(malloc(resp_body.size() + 1));
    if (response->body) {
        std::memcpy(response->body, resp_body.c_str(), resp_body.size() + 1);
        response->body_len = static_cast<int>(resp_body.size());
    } else {
        response->body_len = 0;
    }

    return 0;
}

// ── Event Trampoline ─────────────────────────────────────────────
//
// Bridges C library event callbacks to the C++ std::function members.
static void event_trampoline(allow2_event_type_t event_type,
                             const void* event_data,
                             void* user_data) {
    auto* daemon = static_cast<Daemon*>(user_data);
    if (!daemon) {
        return;
    }

    switch (event_type) {
        case ALLOW2_EVENT_BLOCKED: {
            if (daemon->onBlocked) {
                auto* data = static_cast<const allow2_blocked_event_t*>(event_data);
                daemon->onBlocked(
                    data->blocked != 0,
                    data->reason ? data->reason : ""
                );
            }
            break;
        }
        case ALLOW2_EVENT_WARNING: {
            if (daemon->onWarning) {
                auto* data = static_cast<const allow2_warning_event_t*>(event_data);
                // Map C warning level to C++ enum
                WarningLevel level = static_cast<WarningLevel>(data->level);
                daemon->onWarning(level, data->remaining);
            }
            break;
        }
        case ALLOW2_EVENT_CREDENTIALS_INVALIDATED: {
            if (daemon->onCredentialsInvalidated) {
                daemon->onCredentialsInvalidated();
            }
            break;
        }
        case ALLOW2_EVENT_CHILDREN_UPDATED: {
            if (daemon->onChildrenUpdated) {
                auto* data = static_cast<const allow2_children_event_t*>(event_data);
                std::vector<Child> children;
                children.reserve(data->count);
                for (int i = 0; i < data->count; ++i) {
                    children.push_back(child_from_c(&data->children[i]));
                }
                daemon->onChildrenUpdated(children);
            }
            break;
        }
        default:
            break;
    }
}

// ── Constructor / Destructor ─────────────────────────────────────

Daemon::Daemon(const std::string& device_token,
               Environment env,
               HttpPostFn http_fn,
               std::shared_ptr<CredentialStore> store)
    : http_fn_(std::move(http_fn))
    , credential_store_(std::move(store))
    , device_token_(device_token)
    , env_(env)
{
    // Build the C configuration struct
    allow2_config_t config;
    std::memset(&config, 0, sizeof(config));

    config.device_token = device_token_.c_str();
    config.environment = env_to_string(env_);
    config.http_fn = http_trampoline;
    config.event_fn = event_trampoline;
    config.user_data = this;

    ctx_ = allow2_create(&config);
    if (!ctx_) {
        throw std::runtime_error("allow2_create() failed: could not initialise C context");
    }

    // Auto-load credentials if a store is provided
    if (credential_store_) {
        loadCredentials();
    }
}

Daemon::~Daemon() {
    if (ctx_) {
        allow2_destroy(ctx_);
        ctx_ = nullptr;
    }
}

// ── State Queries ────────────────────────────────────────────────

bool Daemon::isPaired() const {
    return allow2_is_paired(ctx_) != 0;
}

std::vector<Child> Daemon::getChildren() const {
    return children_;
}

std::optional<Child> Daemon::getCurrentChild() const {
    return current_child_;
}

// ── Lifecycle ────────────────────────────────────────────────────

void Daemon::loadCredentials() {
    if (!credential_store_) {
        return;
    }

    uint64_t user_id = 0;
    uint64_t pair_id = 0;
    std::string pair_token;

    if (credential_store_->load(user_id, pair_id, pair_token)) {
        allow2_set_credentials(ctx_, user_id, pair_id, pair_token.c_str());
    }
}

// ── Pairing ──────────────────────────────────────────────────────

PairingSession Daemon::initPairing(const std::string& device_name,
                                   PairingMethod method) {
    allow2_pairing_method_t c_method =
        (method == PairingMethod::PINCode)
            ? ALLOW2_PAIRING_PIN
            : ALLOW2_PAIRING_QR;

    allow2_pairing_session_t c_session;
    std::memset(&c_session, 0, sizeof(c_session));

    int err = allow2_init_pairing(ctx_, device_name.c_str(), c_method, &c_session);
    if (err != 0) {
        throw std::runtime_error("allow2_init_pairing() failed with code " + std::to_string(err));
    }

    PairingSession session;
    session.session_id = c_session.session_id ? c_session.session_id : "";
    session.qr_code_data = c_session.qr_code_data ? c_session.qr_code_data : "";
    session.web_pairing_url = c_session.web_pairing_url ? c_session.web_pairing_url : "";
    session.pin_code = c_session.pin_code ? c_session.pin_code : "";

    allow2_pairing_session_free(&c_session);

    return session;
}

PairingStatus Daemon::checkPairingStatus(const std::string& session_id) {
    allow2_pairing_status_t c_status;
    std::memset(&c_status, 0, sizeof(c_status));

    int err = allow2_check_pairing_status(ctx_, session_id.c_str(), &c_status);
    if (err != 0) {
        throw std::runtime_error("allow2_check_pairing_status() failed with code " + std::to_string(err));
    }

    PairingStatus status;
    status.completed = c_status.completed != 0;
    status.user_id = c_status.user_id;
    status.pair_id = c_status.pair_id;
    status.pair_token = c_status.pair_token ? c_status.pair_token : "";

    for (int i = 0; i < c_status.child_count; ++i) {
        status.children.push_back(child_from_c(&c_status.children[i]));
    }

    // Persist credentials on successful pairing
    if (status.completed && credential_store_) {
        credential_store_->save(status.user_id, status.pair_id, status.pair_token);
    }

    // Update local children cache
    if (status.completed) {
        children_ = status.children;
    }

    allow2_pairing_status_free(&c_status);

    return status;
}

// ── Child Selection ──────────────────────────────────────────────

bool Daemon::selectChild(uint64_t child_id, const std::string& pin) {
    int result = allow2_select_child(ctx_, child_id, pin.c_str());
    if (result != 0) {
        return false;
    }

    // Update current child from the local cache
    current_child_ = std::nullopt;
    for (const auto& child : children_) {
        if (child.id == child_id) {
            current_child_ = child;
            break;
        }
    }

    return true;
}

void Daemon::clearCurrentChild() {
    allow2_clear_child(ctx_);
    current_child_ = std::nullopt;
}

// ── Permission Check ─────────────────────────────────────────────

CheckResult Daemon::check(const std::vector<ActivityCheck>& activities, bool log) {
    // Build C activity array
    std::vector<allow2_activity_check_t> c_activities(activities.size());
    for (size_t i = 0; i < activities.size(); ++i) {
        c_activities[i].id = activities[i].id;
        c_activities[i].log = (activities[i].log && log) ? 1 : 0;
    }

    allow2_check_result_t c_result;
    std::memset(&c_result, 0, sizeof(c_result));

    int err = allow2_check(ctx_,
                           c_activities.data(),
                           static_cast<int>(c_activities.size()),
                           &c_result);
    if (err != 0) {
        throw std::runtime_error("allow2_check() failed with code " + std::to_string(err));
    }

    CheckResult result = check_result_from_c(&c_result);

    allow2_check_result_free(&c_result);

    return result;
}

// ── Warnings ─────────────────────────────────────────────────────

WarningLevel Daemon::processWarning(int remaining_seconds) {
    if (remaining_seconds <= 0) {
        return WarningLevel::Blocked;
    }
    if (remaining_seconds <= 10) {
        return WarningLevel::TenSeconds;
    }
    if (remaining_seconds <= 30) {
        return WarningLevel::ThirtySeconds;
    }
    if (remaining_seconds <= 60) {
        return WarningLevel::OneMinute;
    }
    if (remaining_seconds <= 5 * 60) {
        return WarningLevel::FiveMinutes;
    }
    if (remaining_seconds <= 15 * 60) {
        return WarningLevel::FifteenMinutes;
    }
    return WarningLevel::None;
}

void Daemon::resetWarnings() {
    allow2_reset_warnings(ctx_);
}

// ── Offline Cache ────────────────────────────────────────────────

void Daemon::cacheResult(const CheckResult& result) {
    cached_result_ = result;
    cached_result_time_ = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now().time_since_epoch()
    ).count();
}

std::optional<CheckResult> Daemon::getCachedResult() const {
    return cached_result_;
}

bool Daemon::isInGracePeriod(int grace_seconds) const {
    if (!cached_result_.has_value() || cached_result_time_ == 0) {
        return false;
    }

    int64_t now = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now().time_since_epoch()
    ).count();

    return (now - cached_result_time_) < grace_seconds;
}

void Daemon::clearCache() {
    cached_result_ = std::nullopt;
    cached_result_time_ = 0;
}

// ── Request More Time ────────────────────────────────────────────

uint64_t Daemon::requestMoreTime(uint64_t activity_id, int minutes,
                                 const std::string& message) {
    uint64_t request_id = 0;

    int err = allow2_request_more_time(ctx_, activity_id, minutes,
                                       message.empty() ? nullptr : message.c_str(),
                                       &request_id);
    if (err != 0) {
        throw std::runtime_error("allow2_request_more_time() failed with code " + std::to_string(err));
    }

    return request_id;
}

// ── Feedback ─────────────────────────────────────────────────────

static const char* feedback_category_to_cstr(FeedbackCategory category) {
    switch (category) {
        case FeedbackCategory::Bypass:         return "bypass";
        case FeedbackCategory::MissingFeature: return "missing_feature";
        case FeedbackCategory::NotWorking:     return "not_working";
        case FeedbackCategory::Question:       return "question";
        case FeedbackCategory::Other:          return "other";
    }
    return "other";
}

uint64_t Daemon::submitFeedback(FeedbackCategory category,
                                const std::string& message,
                                const DeviceContext& ctx) {
    allow2_device_context_t c_ctx;
    std::memset(&c_ctx, 0, sizeof(c_ctx));
    c_ctx.device_name = ctx.device_name.empty() ? nullptr : ctx.device_name.c_str();
    c_ctx.os_version = ctx.os_version.empty() ? nullptr : ctx.os_version.c_str();
    c_ctx.app_version = ctx.app_version.empty() ? nullptr : ctx.app_version.c_str();
    c_ctx.locale = ctx.locale.empty() ? nullptr : ctx.locale.c_str();

    uint64_t discussion_id = 0;

    int err = allow2_submit_feedback(ctx_,
                                     feedback_category_to_cstr(category),
                                     message.c_str(),
                                     &c_ctx,
                                     &discussion_id);
    if (err != 0) {
        throw std::runtime_error("allow2_submit_feedback() failed with code " + std::to_string(err));
    }

    return discussion_id;
}

std::vector<FeedbackThread> Daemon::loadFeedback() {
    allow2_feedback_list_t c_list;
    std::memset(&c_list, 0, sizeof(c_list));

    int err = allow2_load_feedback(ctx_, &c_list);
    if (err != 0) {
        throw std::runtime_error("allow2_load_feedback() failed with code " + std::to_string(err));
    }

    std::vector<FeedbackThread> threads;
    threads.reserve(c_list.count);
    for (int i = 0; i < c_list.count; ++i) {
        const allow2_feedback_thread_t* ft = &c_list.threads[i];
        FeedbackThread thread;
        thread.id = ft->id;
        thread.category = ft->category ? ft->category : "";
        thread.status = ft->status ? ft->status : "";
        thread.created_at = ft->created_at;
        thread.child_name = ft->child_name ? ft->child_name : "";
        thread.message_count = ft->message_count;
        threads.push_back(std::move(thread));
    }

    allow2_feedback_list_free(&c_list);

    return threads;
}

uint64_t Daemon::feedbackReply(uint64_t discussion_id,
                               const std::string& message) {
    uint64_t message_id = 0;

    int err = allow2_feedback_reply(ctx_, discussion_id, message.c_str(), &message_id);
    if (err != 0) {
        throw std::runtime_error("allow2_feedback_reply() failed with code " + std::to_string(err));
    }

    return message_id;
}

// ── Updates ──────────────────────────────────────────────────────

std::vector<Child> Daemon::getUpdates() {
    allow2_children_list_t c_list;
    std::memset(&c_list, 0, sizeof(c_list));

    int err = allow2_get_updates(ctx_, &c_list);
    if (err != 0) {
        throw std::runtime_error("allow2_get_updates() failed with code " + std::to_string(err));
    }

    children_.clear();
    children_.reserve(c_list.count);
    for (int i = 0; i < c_list.count; ++i) {
        children_.push_back(child_from_c(&c_list.children[i]));
    }

    allow2_children_list_free(&c_list);

    if (onChildrenUpdated) {
        onChildrenUpdated(children_);
    }

    return children_;
}

} // namespace allow2
