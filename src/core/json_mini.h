// SPDX-License-Identifier: MIT
// Minimal zero-dependency JSON DOM parser (no exceptions, no RTTI) for course.json packs.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

namespace mm {

struct JsonVal {
    enum class Type : uint8_t {
        Null = 0,
        Bool = 1,
        Number = 2,
        String = 3,
        Array = 4,
        Object = 5,
    };

    Type type = Type::Null;
    bool b = false;
    double num = 0.0;
    std::string str;
    std::vector<JsonVal> arr;
    std::vector<std::pair<std::string, JsonVal>> obj;

    bool is_null() const { return type == Type::Null; }
    bool is_bool() const { return type == Type::Bool; }
    bool is_num() const { return type == Type::Number; }
    bool is_str() const { return type == Type::String; }
    bool is_arr() const { return type == Type::Array; }
    bool is_obj() const { return type == Type::Object; }

    const JsonVal* get(const char* key) const;
    const char* get_str(const char* key, const char* def = "") const;
    double get_num(const char* key, double def = 0.0) const;
    int get_int(const char* key, int def = 0) const;
    bool get_bool(const char* key, bool def = false) const;
};

bool parse_json(const char* src, size_t len, JsonVal& out);

} // namespace mm
