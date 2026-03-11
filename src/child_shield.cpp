#include "allow2/child_shield.hpp"

#include <allow2.h>

#include <cstring>
#include <string>

namespace allow2 {

std::string ChildShield::hashPin(const std::string& pin, const std::string& salt) {
    char hash_buf[65] = {0}; // SHA-256 hex = 64 chars + NUL

    int err = allow2_hash_pin(pin.c_str(), salt.c_str(), hash_buf, sizeof(hash_buf));
    if (err != 0) {
        return "";
    }

    return std::string(hash_buf);
}

bool ChildShield::verifyPin(const std::string& pin,
                            const std::string& hash,
                            const std::string& salt) {
    return allow2_verify_pin(pin.c_str(), hash.c_str(), salt.c_str()) != 0;
}

} // namespace allow2
