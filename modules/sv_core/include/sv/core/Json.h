#pragma once
// Minimal JSON value, parser and writer (RFC 8259). Object keys keep insertion order; the writer can
// emit canonical form (sorted keys, no whitespace) for content hashing (doc 09).
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sv::json {

class Value
{
public:
    enum class Type { null, boolean, number, string, array, object };
    using Array  = std::vector<Value>;
    using Object = std::vector<std::pair<std::string, Value>>;

    Value() = default;
    Value (std::nullptr_t) {}
    Value (bool b) : type_ (Type::boolean), bool_ (b) {}
    Value (double d) : type_ (Type::number), num_ (d) {}
    Value (int i) : type_ (Type::number), num_ (i) {}
    Value (std::int64_t i) : type_ (Type::number), num_ ((double) i) {}
    Value (const char* s) : type_ (Type::string), str_ (s) {}
    Value (std::string s) : type_ (Type::string), str_ (std::move (s)) {}
    static Value array()  { Value v; v.type_ = Type::array;  return v; }
    static Value object() { Value v; v.type_ = Type::object; return v; }

    Type type() const { return type_; }
    bool isNull() const   { return type_ == Type::null; }
    bool isString() const { return type_ == Type::string; }
    bool isNumber() const { return type_ == Type::number; }
    bool isArray() const  { return type_ == Type::array; }
    bool isObject() const { return type_ == Type::object; }
    bool isBool() const   { return type_ == Type::boolean; }

    bool asBool (bool fallback = false) const { return type_ == Type::boolean ? bool_ : fallback; }
    double asNumber (double fallback = 0) const { return type_ == Type::number ? num_ : fallback; }
    const std::string& asString() const { static const std::string empty; return type_ == Type::string ? str_ : empty; }
    const Array& items() const { static const Array empty; return type_ == Type::array ? arr_ : empty; }
    const Object& members() const { static const Object empty; return type_ == Type::object ? obj_ : empty; }

    /** Object member or a null value. */
    const Value& operator[] (std::string_view key) const;
    Value& set (std::string key, Value v);   // object
    Value& push (Value v);                    // array

private:
    Type type_ = Type::null;
    bool bool_ = false;
    double num_ = 0;
    std::string str_;
    Array arr_;
    Object obj_;
};

struct ParseError { std::size_t offset = 0; std::string message; };

std::optional<Value> parse (std::string_view text, ParseError* error = nullptr);
/** Compact writer. canonical = sort object keys (bytewise) — used for hashing. */
std::string write (const Value& v, bool canonical = false);

} // namespace sv::json
