#pragma once

#include "allow2/models.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <optional>

// Forward-declare the opaque C context type from liballow2.
// The actual definition lives in <allow2.h>.
typedef struct allow2_ctx allow2_t;

namespace allow2 {

// ── HTTP Callback ────────────────────────────────────────────────
//
// The consumer MUST supply an HTTP POST implementation. This keeps
// the C++ SDK transport-agnostic (libcurl, Boost.Beast, Qt, etc.).
//
// Return 0 on success, non-zero on transport error.
// Fill status_code with the HTTP status and response_body with the
// response payload (JSON).
using HttpPostFn = std::function<int(
    const std::string& url,
    const std::string& body,
    int& status_code,
    std::string& response_body
)>;

// ── Credential Store Interface ───────────────────────────────────
//
// Platform-specific credential persistence. The default Daemon
// constructor accepts nullptr, in which case credentials are held
// in memory only and lost on process exit.
class CredentialStore {
public:
    virtual ~CredentialStore() = default;

    virtual bool save(uint64_t user_id, uint64_t pair_id,
                      const std::string& pair_token) = 0;
    virtual bool load(uint64_t& user_id, uint64_t& pair_id,
                      std::string& pair_token) = 0;
    virtual bool clear() = 0;
};

// ── Daemon ───────────────────────────────────────────────────────
//
// Main orchestrator wrapping the liballow2 C library. Manages the
// full device lifecycle: pairing, child selection, check loop,
// warnings, offline caching, requests, and feedback.
class Daemon {
public:
    /// Construct with a device token (identifies the application/version).
    ///
    /// \param device_token   Application version token registered at developer.allow2.com
    /// \param env            Target environment (Production, Staging, Sandbox)
    /// \param http_fn        Transport callback — MUST be provided for any network calls
    /// \param store          Optional persistent credential store
    Daemon(const std::string& device_token,
           Environment env = Environment::Production,
           HttpPostFn http_fn = nullptr,
           std::shared_ptr<CredentialStore> store = nullptr);

    ~Daemon();

    // Non-copyable, non-movable (owns a C context pointer)
    Daemon(const Daemon&) = delete;
    Daemon& operator=(const Daemon&) = delete;
    Daemon(Daemon&&) = delete;
    Daemon& operator=(Daemon&&) = delete;

    // ── State Queries ────────────────────────────────────────────

    /// True if the device has valid pairing credentials.
    bool isPaired() const;

    /// Return the children list from the last getUpdates / pairing response.
    std::vector<Child> getChildren() const;

    /// Return the currently selected child, or std::nullopt.
    std::optional<Child> getCurrentChild() const;

    // ── Lifecycle ────────────────────────────────────────────────

    /// Load credentials from the credential store (if any).
    /// Called automatically during construction if a store is provided.
    void loadCredentials();

    // ── Pairing ──────────────────────────────────────────────────

    /// Initiate a new pairing session.
    ///
    /// \param device_name  Human-readable name shown to the parent
    /// \param method       QRCode or PINCode
    /// \return Session info (session_id, qr_code_data or pin_code)
    /// \throws std::runtime_error on transport or API error
    PairingSession initPairing(const std::string& device_name,
                               PairingMethod method = PairingMethod::QRCode);

    /// Poll whether the parent has completed pairing.
    ///
    /// \param session_id  From initPairing()
    /// \return Status including completion flag and credentials if done
    /// \throws std::runtime_error on transport or API error
    PairingStatus checkPairingStatus(const std::string& session_id);

    // ── Child Selection ──────────────────────────────────────────

    /// Select a child by ID with PIN verification.
    ///
    /// \param child_id  The child's Allow2 ID
    /// \param pin       The child's raw PIN string
    /// \return true if the child was selected (PIN matched or not required)
    bool selectChild(uint64_t child_id, const std::string& pin);

    /// Clear the current child selection.
    void clearCurrentChild();

    // ── Permission Check ─────────────────────────────────────────

    /// Run a permission check for the given activities.
    ///
    /// \param activities  Activities to check (id + whether to log)
    /// \param log         Default log flag applied when ActivityCheck::log is true
    /// \return Per-activity results and day type info
    /// \throws std::runtime_error on transport or API error
    CheckResult check(const std::vector<ActivityCheck>& activities,
                      bool log = true);

    // ── Warnings ─────────────────────────────────────────────────

    /// Map remaining seconds to the appropriate warning level.
    WarningLevel processWarning(int remaining_seconds);

    /// Reset all warning state (e.g., after child change or time extension).
    void resetWarnings();

    // ── Offline Cache ────────────────────────────────────────────

    /// Cache a check result for offline use.
    void cacheResult(const CheckResult& result);

    /// Retrieve the cached check result, or std::nullopt if none.
    std::optional<CheckResult> getCachedResult() const;

    /// True if the last cached result is within the grace period.
    bool isInGracePeriod(int grace_seconds = 300) const;

    /// Clear the offline cache.
    void clearCache();

    // ── Request More Time ────────────────────────────────────────

    /// Submit a "Request More Time" request on behalf of the current child.
    ///
    /// \param activity_id  The activity to request more time for
    /// \param minutes      Requested duration in minutes
    /// \param message      Optional message to the parent
    /// \return The request ID
    /// \throws std::runtime_error on transport or API error
    uint64_t requestMoreTime(uint64_t activity_id, int minutes,
                             const std::string& message = "");

    // ── Feedback ─────────────────────────────────────────────────

    /// Submit feedback from the device/child.
    ///
    /// \return The discussion ID
    /// \throws std::runtime_error on transport or API error
    uint64_t submitFeedback(FeedbackCategory category,
                            const std::string& message,
                            const DeviceContext& ctx = {});

    /// Load all feedback threads for this device.
    std::vector<FeedbackThread> loadFeedback();

    /// Reply to an existing feedback thread.
    ///
    /// \return The message ID
    uint64_t feedbackReply(uint64_t discussion_id,
                           const std::string& message);

    // ── Updates ──────────────────────────────────────────────────

    /// Poll for child/activity data updates from the server.
    std::vector<Child> getUpdates();

    // ── Event Callbacks ──────────────────────────────────────────
    //
    // Set these before calling check(). They are invoked synchronously
    // from the calling thread — keep handlers fast.

    std::function<void(bool blocked, const std::string& reason)> onBlocked;
    std::function<void(WarningLevel level, int remaining)> onWarning;
    std::function<void()> onCredentialsInvalidated;
    std::function<void(const std::vector<Child>&)> onChildrenUpdated;

private:
    // The http trampoline needs access to http_fn_ to bridge C callbacks
    // to C++ std::function. Declared as friend to keep http_fn_ private.
    friend int http_trampoline_fn(const char*, const char*,
                                  struct allow2_http_response*, void*);

    allow2_t* ctx_ = nullptr;
    HttpPostFn http_fn_;
    std::shared_ptr<CredentialStore> credential_store_;
    std::string device_token_;
    Environment env_;

    // Cached state (mirrors what the C library tracks)
    std::vector<Child> children_;
    std::optional<Child> current_child_;
    std::optional<CheckResult> cached_result_;
    int64_t cached_result_time_ = 0;
};

} // namespace allow2
