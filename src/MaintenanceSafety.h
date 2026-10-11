#pragma once
#include <string>
#include <cstdio>
#include <algorithm>

namespace MaintenanceSafety {
// Input is UTF-8. Never escape CP932 bytes before converting them to UTF-8.
inline std::string EscapeJson(const std::string& value) {
    std::string out;
    for (unsigned char c : value) {
        switch (c) {
        case '\\': out += "\\\\"; break;
        case '"': out += "\\\""; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) { char buffer[7]; std::snprintf(buffer, sizeof(buffer), "\\u%04x", c); out += buffer; }
            else out += static_cast<char>(c);
        }
    }
    return out;
}

inline std::string ReplaceUtf8(std::string text, const std::string& marker, const std::string& replacement) {
    if (marker.empty()) return text;
    size_t pos = 0;
    while ((pos = text.find(marker, pos)) != std::string::npos) {
        text.replace(pos, marker.size(), replacement);
        pos += replacement.size();
    }
    return text;
}

inline int PositiveInteger(const std::string& text, int fallback, int maximum) {
    try {
        size_t consumed = 0;
        const auto value = std::stoi(text, &consumed);
        if (consumed == text.size() && value > 0) return std::min(value, maximum);
    } catch (...) {}
    return fallback;
}
}
