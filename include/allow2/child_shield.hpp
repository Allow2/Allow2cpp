#pragma once

#include <string>
#include <cstdint>

namespace allow2 {

/// PIN hashing and constant-time verification utilities.
///
/// Uses SHA-256 with a per-child salt, matching the Brave browser
/// and Node SDK implementations.
class ChildShield {
public:
    /// Hash a raw PIN with the given salt.
    ///
    /// \param pin   The raw PIN string (e.g., "1234")
    /// \param salt  Hex-encoded salt from the child record
    /// \return Hex-encoded SHA-256 hash
    static std::string hashPin(const std::string& pin,
                               const std::string& salt);

    /// Verify a PIN against a stored hash + salt using constant-time comparison.
    ///
    /// \param pin   The raw PIN to verify
    /// \param hash  The expected hex-encoded hash
    /// \param salt  The hex-encoded salt
    /// \return true if the PIN matches
    static bool verifyPin(const std::string& pin,
                          const std::string& hash,
                          const std::string& salt);
};

} // namespace allow2
