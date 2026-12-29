// KEPT COPY, do not edit: modules/sv_recipe/src/StrictJson.h of commit 6b1e3487 (recipe schema 1.0), made by tools/make_compat10.py.
#pragma once
// Strict RFC 8259 reader for recipes (internal to sv_recipe). Stricter than sv::json on purpose:
// duplicate object keys, invalid UTF-8, lone surrogates, leading '+' or zeros, a byte-order mark and
// trailing text are errors, so nothing in a recipe can be silently ignored or overridden (doc 09 §4.6).
// Number lexemes are kept as text so integer members are read exactly.
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace sv::recipe10::detail {

struct JMember;

struct JNode
{
    enum class Kind { null, boolean, number, string, array, object };
    Kind kind = Kind::null;
    bool boolean = false;
    std::string text;                                       // string value, or the number's lexeme
    std::vector<JNode> items;                               // array
    std::vector<JMember> members;                           // object, in document order
    std::size_t offset = 0;                                 // byte offset in the document
};

struct JMember
{
    std::string key;
    JNode value;
};

struct JError { std::size_t offset = 0; std::string message; };

/** Parses a whole document. Returns false and fills `error` on the first error. */
bool parseStrict (std::string_view text, JNode& out, JError& error);

/** True when `s` is well-formed UTF-8 (no overlongs, surrogates or code points above U+10FFFF). */
bool isValidUtf8 (std::string_view s);
/** Number of Unicode code points in well-formed UTF-8 (JSON Schema string length). */
std::size_t codePointCount (std::string_view s);

const char* kindName (JNode::Kind k);

} // namespace sv::recipe10::detail
