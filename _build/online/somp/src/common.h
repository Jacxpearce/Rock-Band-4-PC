#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Somp {

constexpr int kPublicKeyBytes = 64;
constexpr int kPrivateKeyBytes = 32;

std::string Base64Encode(const unsigned char* data, size_t size);
bool Base64Decode(std::string_view text, std::vector<unsigned char>& out);

// `text` as a JSON string literal, quotes included.
std::string JsonString(std::string_view text);

// A player-supplied string that is safe to log: short printable names as they are, anything that
// could be a token as its length only.
std::string LogSafe(std::string_view text);

} // namespace Somp
