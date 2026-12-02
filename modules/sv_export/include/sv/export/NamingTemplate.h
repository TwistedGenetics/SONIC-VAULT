#pragma once
// Naming templates, `naming-template/1.0` (architecture §5.1):
//   template := ( literal | "{{" | "}}" | field )*
//   field    := "{" token [ ":" format ] ( "|" filter )* [ "=" default ] "}"
// Formats: integers "03" or "3" (zero-padded to that width), decimals ".2" (fixed decimals).
// Filters (ASCII letters only in this version): upper, lower, nospace. Pure and deterministic.
#include "sv/core/Util.h"
#include "sv/export/Errors.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::exp {

inline constexpr const char* namingTemplateVersion = "naming-template/1.0";

enum class Accidental { sharpHash, sharpS, flat };

struct TemplateOptions
{
    sv::NoteNaming noteNaming = sv::NoteNaming::c3IsMiddleC;   // D-12 display convention
    Accidental accidental = Accidental::sharpHash;
};

struct TemplateValue
{
    enum class Kind { none, text, integer, decimal, note };
    Kind kind = Kind::none;
    std::string text;
    std::int64_t integer = 0;
    double decimal = 0;
    int midi = 0;

    static TemplateValue ofText (std::string s) { TemplateValue v; v.kind = Kind::text; v.text = std::move (s); return v; }
    static TemplateValue ofInteger (std::int64_t i) { TemplateValue v; v.kind = Kind::integer; v.integer = i; return v; }
    static TemplateValue ofDecimal (double d) { TemplateValue v; v.kind = Kind::decimal; v.decimal = d; return v; }
    static TemplateValue ofNote (int m) { TemplateValue v; v.kind = Kind::note; v.midi = m; return v; }
};

using TemplateValues = std::map<std::string, TemplateValue, std::less<>>;

struct RenderedName
{
    std::string text;                  // before file-system sanitising
    std::vector<std::string> missing;  // tokens that had no value and no default
};

class NamingTemplate
{
public:
    static Result<NamingTemplate> parse (std::string_view);
    RenderedName render (const TemplateValues&, const TemplateOptions& = {}) const;
    const std::string& source() const { return src_; }

    /** Every token the language knows, with its value kind. */
    static const std::map<std::string, TemplateValue::Kind, std::less<>>& tokens();

private:
    enum class Filter { upper, lower, nospace };
    struct Field
    {
        std::string token;
        TemplateValue::Kind kind = TemplateValue::Kind::text;
        int width = -1;      // integers
        int decimals = -1;   // decimals
        std::vector<Filter> filters;
        std::optional<std::string> fallback;
    };
    struct Piece { bool isField = false; std::string literal; Field field; };
    std::vector<Piece> pieces_;
    std::string src_;
};

/** Note name in the given convention: 60 → "C3" (C3 = middle C) or "C4"; accidentals "#", "s" or flats. */
std::string noteName (int midi, sv::NoteNaming, Accidental);

/** Locale-independent decimal text: whole numbers without decimals, otherwise up to two decimals with
 *  trailing zeros removed; with decimals >= 0, exactly that many. */
std::string formatDecimal (double, int decimals = -1);

} // namespace sv::exp
