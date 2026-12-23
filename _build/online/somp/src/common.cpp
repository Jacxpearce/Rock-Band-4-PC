#include "common.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>

namespace Somp {

namespace {

constexpr std::string_view kAlphabet =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

} // namespace

std::string Base64Encode(const unsigned char* data, size_t size) {
    std::string out;
    for (size_t i = 0; i < size; i += 3) {
        const uint32_t n = (data[i] << 16) | (i + 1 < size ? data[i + 1] << 8 : 0) |
                           (i + 2 < size ? data[i + 2] : 0);
        out += kAlphabet[(n >> 18) & 63];
        out += kAlphabet[(n >> 12) & 63];
        out += i + 1 < size ? kAlphabet[(n >> 6) & 63] : '=';
        out += i + 2 < size ? kAlphabet[n & 63] : '=';
    }
    return out;
}

bool Base64Decode(std::string_view text, std::vector<unsigned char>& out) {
    out.clear();
    uint32_t bits = 0;
    int count = 0;
    for (const char c : text) {
        if (c == '=') {
            break;
        }
        const size_t value = kAlphabet.find(c);
        if (value == std::string_view::npos) {
            return false;
        }
        bits = (bits << 6) | static_cast<uint32_t>(value);
        count += 6;
        if (count >= 8) {
            count -= 8;
            out.push_back(static_cast<unsigned char>(bits >> count));
        }
    }
    return true;
}

std::string JsonString(std::string_view text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            std::array<char, 8> buffer{};
            std::snprintf(buffer.data(), buffer.size(), "\\u%04x", c);
            out += buffer.data();
        } else {
            out += c;
        }
    }
    return out + '"';
}

std::string LogSafe(std::string_view text) {
    const bool printable = std::all_of(text.begin(), text.end(), [](unsigned char c) {
        return std::isprint(c) != 0 || c >= 0x80;
    });
    if (printable && text.size() <= 20) {
        return std::string{text};
    }
    return "<" + std::to_string(text.size()) + " characters>";
}

} // namespace Somp
