#include "net/json_fields.h"

#include <cctype>
#include <charconv>

namespace net {

namespace {

// Where the value of "key" starts in `json` (just past its colon and any spaces), or npos if the
// key is not there. Matches the key in quotes, so "id" never matches inside, say, "valid".
std::size_t ValueStart(std::string_view json, std::string_view key) {
    const std::string quoted = "\"" + std::string(key) + "\"";
    std::size_t pos = json.find(quoted);
    while (pos != std::string_view::npos) {
        std::size_t i = pos + quoted.size();
        while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) {
            ++i;
        }
        if (i < json.size() && json[i] == ':') {
            ++i;
            while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) {
                ++i;
            }
            return i;
        }
        // The same text as a value rather than a key (e.g. "city": "id"): keep looking.
        pos = json.find(quoted, pos + 1);
    }
    return std::string_view::npos;
}

} // namespace

std::optional<double> NumberField(std::string_view json, std::string_view key) {
    const std::size_t start = ValueStart(json, key);
    if (start == std::string_view::npos) {
        return std::nullopt;
    }
    double value = 0.0;
    const auto [end, ec] = std::from_chars(json.data() + start, json.data() + json.size(), value);
    if (ec != std::errc() || end == json.data() + start) {
        return std::nullopt;
    }
    return value;
}

std::optional<std::string> StringField(std::string_view json, std::string_view key) {
    const std::size_t start = ValueStart(json, key);
    if (start == std::string_view::npos || json[start] != '"') {
        return std::nullopt;
    }
    std::string value;
    for (std::size_t i = start + 1; i < json.size(); ++i) {
        const char c = json[i];
        if (c == '"') {
            return value;
        }
        if (c != '\\') {
            value += c;
            continue;
        }
        if (++i >= json.size()) {
            break;
        }
        switch (json[i]) {
        case 'u':
            value += '?';
            i += 4;
            break;
        case 'n':
        case 't':
        case 'r':
            value += ' ';
            break;
        default: // \" \\ \/
            value += json[i];
            break;
        }
    }
    return std::nullopt; // unterminated
}

bool TrueField(std::string_view json, std::string_view key) {
    const std::size_t start = ValueStart(json, key);
    return start != std::string_view::npos && json.substr(start).starts_with("true");
}

} // namespace net
