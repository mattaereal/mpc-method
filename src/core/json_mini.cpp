// SPDX-License-Identifier: MIT
#include "json_mini.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace mm {

const JsonVal* JsonVal::get(const char* key) const {
    if (type != Type::Object || !key) return nullptr;
    for (const auto& kv : obj) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

const char* JsonVal::get_str(const char* key, const char* def) const {
    const JsonVal* v = get(key);
    return (v && v->is_str()) ? v->str.c_str() : def;
}

double JsonVal::get_num(const char* key, double def) const {
    const JsonVal* v = get(key);
    return (v && v->is_num() && isfinite(v->num)) ? v->num : def;
}

int JsonVal::get_int(const char* key, int def) const {
    const JsonVal* v = get(key);
    if (!v || !v->is_num() || !isfinite(v->num)) return def;
    if (v->num < -2147483648.0 || v->num > 2147483647.0) return def;
    return static_cast<int>(v->num);
}

bool JsonVal::get_bool(const char* key, bool def) const {
    const JsonVal* v = get(key);
    if (!v) return def;
    if (v->is_bool()) return v->b;
    if (v->is_num()) return v->num != 0.0;
    return def;
}

namespace {

class Parser {
public:
    Parser(const char* s, size_t n) : s_(s), n_(n), p_(0), depth_(0) {}

    bool parse_root(JsonVal& out) {
        skip_ws();
        if (!parse_val(out)) return false;
        skip_ws();
        return p_ == n_;
    }

private:
    void skip_ws() {
        while (p_ < n_) {
            char c = s_[p_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') ++p_;
            else break;
        }
    }

    bool parse_val(JsonVal& out) {
        if (++depth_ > 32) return false;
        skip_ws();
        if (p_ >= n_) return false;
        char c = s_[p_];
        bool ok = false;
        if (c == '{') ok = parse_obj(out);
        else if (c == '[') ok = parse_arr(out);
        else if (c == '"') {
            out.type = JsonVal::Type::String;
            ok = parse_str(out.str);
        } else if (c == 't' && p_ + 4 <= n_ && memcmp(s_ + p_, "true", 4) == 0) {
            p_ += 4;
            out.type = JsonVal::Type::Bool;
            out.b = true;
            ok = true;
        } else if (c == 'f' && p_ + 5 <= n_ && memcmp(s_ + p_, "false", 5) == 0) {
            p_ += 5;
            out.type = JsonVal::Type::Bool;
            out.b = false;
            ok = true;
        } else if (c == 'n' && p_ + 4 <= n_ && memcmp(s_ + p_, "null", 4) == 0) {
            p_ += 4;
            out.type = JsonVal::Type::Null;
            ok = true;
        } else if (c == '-' || (c >= '0' && c <= '9')) {
            ok = parse_num(out);
        }
        --depth_;
        return ok;
    }

    bool parse_str(std::string& out) {
        if (p_ >= n_ || s_[p_] != '"') return false;
        ++p_;
        out.clear();
        while (p_ < n_) {
            char c = s_[p_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (p_ >= n_) return false;
                char e = s_[p_++];
                switch (e) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u':
                        if (p_ + 4 > n_) return false;
                        // Map ASCII \u00XX cleanly; substitute '?' for non-ASCII
                        {
                            unsigned int code = 0;
                            for (int i = 0; i < 4; ++i) {
                                char h = s_[p_++];
                                code <<= 4;
                                if (h >= '0' && h <= '9') code |= static_cast<unsigned int>(h - '0');
                                else if (h >= 'a' && h <= 'f') code |= static_cast<unsigned int>(10 + h - 'a');
                                else if (h >= 'A' && h <= 'F') code |= static_cast<unsigned int>(10 + h - 'A');
                                else return false;
                            }
                            out.push_back((code >= 32 && code <= 126) ? static_cast<char>(code) : '?');
                        }
                        break;
                    default:
                        out.push_back(e);
                        break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parse_num(JsonVal& out) {
        size_t start = p_;
        if (s_[p_] == '-') ++p_;
        if (p_ >= n_ || s_[p_] < '0' || s_[p_] > '9') return false;
        while (p_ < n_ && s_[p_] >= '0' && s_[p_] <= '9') ++p_;
        if (p_ < n_ && s_[p_] == '.') {
            ++p_;
            if (p_ >= n_ || s_[p_] < '0' || s_[p_] > '9') return false;
            while (p_ < n_ && s_[p_] >= '0' && s_[p_] <= '9') ++p_;
        }
        if (p_ < n_ && (s_[p_] == 'e' || s_[p_] == 'E')) {
            ++p_;
            if (p_ < n_ && (s_[p_] == '+' || s_[p_] == '-')) ++p_;
            if (p_ >= n_ || s_[p_] < '0' || s_[p_] > '9') return false;
            while (p_ < n_ && s_[p_] >= '0' && s_[p_] <= '9') ++p_;
        }
        std::string tmp(s_ + start, p_ - start);
        char* endp = nullptr;
        double v = strtod(tmp.c_str(), &endp);
        if (!endp || *endp != '\0' || !isfinite(v)) return false;
        out.type = JsonVal::Type::Number;
        out.num = v;
        return true;
    }

    bool parse_arr(JsonVal& out) {
        ++p_; // '['
        out.type = JsonVal::Type::Array;
        out.arr.clear();
        skip_ws();
        if (p_ < n_ && s_[p_] == ']') { ++p_; return true; }
        while (p_ < n_) {
            JsonVal elem;
            if (!parse_val(elem)) return false;
            out.arr.push_back(std::move(elem));
            skip_ws();
            if (p_ < n_ && s_[p_] == ',') { ++p_; continue; }
            if (p_ < n_ && s_[p_] == ']') { ++p_; return true; }
            return false;
        }
        return false;
    }

    bool parse_obj(JsonVal& out) {
        ++p_; // '{'
        out.type = JsonVal::Type::Object;
        out.obj.clear();
        skip_ws();
        if (p_ < n_ && s_[p_] == '}') { ++p_; return true; }
        while (p_ < n_) {
            skip_ws();
            std::string key;
            if (!parse_str(key)) return false;
            skip_ws();
            if (p_ >= n_ || s_[p_] != ':') return false;
            ++p_;
            JsonVal val;
            if (!parse_val(val)) return false;
            out.obj.emplace_back(std::move(key), std::move(val));
            skip_ws();
            if (p_ < n_ && s_[p_] == ',') { ++p_; continue; }
            if (p_ < n_ && s_[p_] == '}') { ++p_; return true; }
            return false;
        }
        return false;
    }

    const char* s_;
    size_t n_;
    size_t p_;
    int depth_;
};

} // namespace

bool parse_json(const char* src, size_t len, JsonVal& out) {
    if (!src || len == 0) return false;
    Parser parser(src, len);
    return parser.parse_root(out);
}

} // namespace mm
