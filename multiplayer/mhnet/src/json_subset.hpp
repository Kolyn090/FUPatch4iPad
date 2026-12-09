#pragma once
// Internal JSON reader shared by the native configuration files. Not a public header.
//
// Strict mode (mhnet.json, unchanged since Stage 4C.2.1): objects, arrays, printable-ASCII strings
// with only \" \\ \/ escapes, non-negative integers of at most 10 digits, true/false/null, depth 4.
// Lenient mode (I1: the PPSSPP server list and the MHNet profile store): additionally UTF-8
// strings, every JSON escape including \uXXXX (surrogate pairs decoded, lone surrogates refused),
// and general JSON numbers (kept as text; `integer` says whether `number` holds a value).
// Both modes refuse duplicate keys, comments, a BOM and trailing data, and bound depth and size.
#include "mhnet/native_config.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mhnet::native::detail {
struct JsonValue {
    enum class Kind : std::uint8_t { object, array, string, number, literal } kind{Kind::literal};
    std::vector<std::pair<std::string, JsonValue>> members{};
    std::vector<JsonValue> items{};
    std::string text{};
    std::uint64_t number{};
    bool integer{true};           // Strict mode: always true for numbers.
};

struct JsonMode {
    bool lenient{};
    int max_depth{4};
    std::size_t max_string{kMaxConfigBytes};
};

class JsonReader {
public:
    JsonReader(std::string_view s, JsonMode mode) : s_(s), mode_(mode) {}
    ConfigStatus document(JsonValue& out) {
        skip();
        if (at_ >= s_.size() || s_[at_] != '{') return ConfigStatus::malformed;
        auto st = value(out, 0); if (st != ConfigStatus::ok) return st;
        skip();
        return at_ == s_.size() ? ConfigStatus::ok : ConfigStatus::malformed;
    }
private:
    std::string_view s_; JsonMode mode_; std::size_t at_{};
    void skip() { while (at_ < s_.size() && (s_[at_] == ' ' || s_[at_] == '\t' || s_[at_] == '\n' || s_[at_] == '\r')) ++at_; }
    bool eat(char c) { skip(); if (at_ < s_.size() && s_[at_] == c) { ++at_; return true; } return false; }
    static void put_utf8(std::string& r, std::uint32_t cp) {
        if (cp < 0x80) r.push_back(static_cast<char>(cp));
        else if (cp < 0x800) { r.push_back(static_cast<char>(0xC0 | (cp >> 6))); r.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
        else if (cp < 0x10000) { r.push_back(static_cast<char>(0xE0 | (cp >> 12))); r.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); r.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
        else { r.push_back(static_cast<char>(0xF0 | (cp >> 18))); r.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F))); r.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); r.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
    }
    bool hex4(std::uint32_t& out) {
        if (s_.size() - at_ < 4) return false;
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s_[at_++]; v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<std::uint32_t>(c - 'A' + 10);
            else return false;
        }
        out = v; return true;
    }
    // One well-formed UTF-8 sequence starting with lead byte `c` (already consumed); appended to r.
    bool utf8_tail(std::string& r, unsigned char c) {
        int n = 0; std::uint32_t cp = 0;
        if (c >= 0xC2 && c <= 0xDF) { n = 1; cp = c & 0x1FU; }
        else if (c >= 0xE0 && c <= 0xEF) { n = 2; cp = c & 0x0FU; }
        else if (c >= 0xF0 && c <= 0xF4) { n = 3; cp = c & 0x07U; }
        else return false;
        if (s_.size() - at_ < static_cast<std::size_t>(n)) return false;
        r.push_back(static_cast<char>(c));
        for (int i = 0; i < n; ++i) {
            const auto b = static_cast<unsigned char>(s_[at_++]);
            if ((b & 0xC0U) != 0x80U) return false;
            cp = (cp << 6) | (b & 0x3FU); r.push_back(static_cast<char>(b));
        }
        // Overlong forms, surrogates and values above U+10FFFF are refused.
        if ((n == 2 && cp < 0x800) || (n == 3 && cp < 0x10000) || (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) return false;
        return true;
    }
    ConfigStatus string(std::string& out) {
        if (at_ >= s_.size() || s_[at_] != '"') return ConfigStatus::malformed;
        ++at_; std::string r;
        while (at_ < s_.size()) {
            const auto c = static_cast<unsigned char>(s_[at_++]);
            if (c == '"') { out = std::move(r); return ConfigStatus::ok; }
            if (c == '\\') {
                if (at_ >= s_.size()) return ConfigStatus::malformed;
                const char e = s_[at_++];
                if (e == '"' || e == '\\' || e == '/') r.push_back(e);
                else if (!mode_.lenient) return ConfigStatus::malformed;   // \u, \n, ... not accepted (ASCII only).
                else if (e == 'b') r.push_back('\b');
                else if (e == 'f') r.push_back('\f');
                else if (e == 'n') r.push_back('\n');
                else if (e == 'r') r.push_back('\r');
                else if (e == 't') r.push_back('\t');
                else if (e == 'u') {
                    std::uint32_t cp = 0; if (!hex4(cp)) return ConfigStatus::malformed;
                    if (cp >= 0xDC00 && cp <= 0xDFFF) return ConfigStatus::malformed;   // Lone low surrogate.
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        std::uint32_t lo = 0;
                        if (s_.size() - at_ < 2 || s_[at_] != '\\' || s_[at_ + 1] != 'u') return ConfigStatus::malformed;
                        at_ += 2; if (!hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) return ConfigStatus::malformed;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    if (cp == 0) return ConfigStatus::malformed;                       // No embedded NUL.
                    put_utf8(r, cp);
                } else return ConfigStatus::malformed;
            } else if (c < 0x20) {
                return ConfigStatus::malformed;
            } else if (c > 0x7e) {
                if (!mode_.lenient) return ConfigStatus::malformed;
                if (c == 0x7f) r.push_back(static_cast<char>(c));
                else if (!utf8_tail(r, c)) return ConfigStatus::malformed;
            } else {
                r.push_back(static_cast<char>(c));
            }
            if (r.size() > mode_.max_string) return ConfigStatus::malformed;
        }
        return ConfigStatus::malformed;
    }
    ConfigStatus number(JsonValue& out) {
        const std::size_t begin = at_;
        if (!mode_.lenient) {
            std::uint64_t n = 0;
            while (at_ < s_.size() && s_[at_] >= '0' && s_[at_] <= '9') {
                if (at_ - begin >= 10) return ConfigStatus::malformed;
                n = n * 10U + static_cast<std::uint64_t>(s_[at_] - '0'); ++at_;
            }
            if (at_ - begin > 1 && s_[begin] == '0') return ConfigStatus::malformed;
            if (at_ < s_.size() && (s_[at_] == '.' || s_[at_] == 'e' || s_[at_] == 'E')) return ConfigStatus::malformed;
            out.kind = JsonValue::Kind::number; out.number = n; return ConfigStatus::ok;
        }
        // Lenient: the JSON number grammar; the text is kept, the value only for small integers.
        const auto digits = [&]() { const std::size_t d = at_; while (at_ < s_.size() && s_[at_] >= '0' && s_[at_] <= '9') ++at_; return at_ - d; };
        bool integer = true;
        if (at_ < s_.size() && s_[at_] == '-') { ++at_; integer = false; }
        const std::size_t int_begin = at_; const std::size_t int_digits = digits();
        if (int_digits == 0 || (int_digits > 1 && s_[int_begin] == '0')) return ConfigStatus::malformed;
        if (at_ < s_.size() && s_[at_] == '.') { ++at_; integer = false; if (digits() == 0) return ConfigStatus::malformed; }
        if (at_ < s_.size() && (s_[at_] == 'e' || s_[at_] == 'E')) {
            ++at_; integer = false;
            if (at_ < s_.size() && (s_[at_] == '+' || s_[at_] == '-')) ++at_;
            if (digits() == 0) return ConfigStatus::malformed;
        }
        if (at_ - begin > 64) return ConfigStatus::malformed;
        out.kind = JsonValue::Kind::number; out.text = std::string(s_.substr(begin, at_ - begin));
        out.integer = integer && int_digits <= 10;
        if (out.integer) { std::uint64_t n = 0; for (std::size_t i = int_begin; i < at_; ++i) n = n * 10U + static_cast<std::uint64_t>(s_[i] - '0'); out.number = n; }
        return ConfigStatus::ok;
    }
    ConfigStatus value(JsonValue& out, int depth) {
        if (depth > mode_.max_depth) return ConfigStatus::malformed;
        skip(); if (at_ >= s_.size()) return ConfigStatus::malformed;
        const char c = s_[at_];
        if (c == '{') {
            ++at_; out.kind = JsonValue::Kind::object;
            if (eat('}')) return ConfigStatus::ok;
            for (;;) {
                skip(); std::string key; auto st = string(key); if (st != ConfigStatus::ok) return st;
                for (const auto& m : out.members) if (m.first == key) return ConfigStatus::duplicate_key;
                if (!eat(':')) return ConfigStatus::malformed;
                JsonValue v; st = value(v, depth + 1); if (st != ConfigStatus::ok) return st;
                out.members.emplace_back(std::move(key), std::move(v));
                if (eat(',')) continue;
                return eat('}') ? ConfigStatus::ok : ConfigStatus::malformed;
            }
        }
        if (c == '[') {
            ++at_; out.kind = JsonValue::Kind::array;
            if (eat(']')) return ConfigStatus::ok;
            for (;;) {
                JsonValue v; auto st = value(v, depth + 1); if (st != ConfigStatus::ok) return st;
                out.items.push_back(std::move(v));
                if (eat(',')) continue;
                return eat(']') ? ConfigStatus::ok : ConfigStatus::malformed;
            }
        }
        if (c == '"') { out.kind = JsonValue::Kind::string; return string(out.text); }
        if ((c >= '0' && c <= '9') || (mode_.lenient && c == '-')) return number(out);
        for (const char* lit : {"true", "false", "null"}) {
            const std::string_view l(lit);
            if (s_.substr(at_, l.size()) == l) { at_ += l.size(); out.kind = JsonValue::Kind::literal; out.text = lit; return ConfigStatus::ok; }
        }
        return ConfigStatus::malformed;   // Signs, fractions, NaN, comments, BOM, ...
    }
};

inline const JsonValue* json_member(const JsonValue& object, std::string_view key) {
    for (const auto& m : object.members) if (m.first == key) return &m.second;
    return nullptr;
}
inline bool json_bool(const JsonValue& v, bool& out) {
    if (v.kind != JsonValue::Kind::literal || (v.text != "true" && v.text != "false")) return false;
    out = v.text == "true"; return true;
}
} // namespace mhnet::native::detail
