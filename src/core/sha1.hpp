#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace uc {

std::array<uint8_t, 20> sha1(const std::string &data);
std::string base64_encode(const uint8_t *data, size_t len);
/* Returns false on malformed input. Ignores no characters: input must be clean base64. */
bool base64_decode(const std::string &in, std::string &out);

} // namespace uc
