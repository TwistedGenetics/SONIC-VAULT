// KEPT COPY, do not edit: modules/sv_recipe/include/sv/recipe/NumberText.h of commit 6b1e3487 (recipe schema 1.0), made by tools/make_compat10.py.
#pragma once
// Canonical number text for recipes (canonical form recipe-canonical/1, doc 09 §1.2).
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace sv::recipe10 {

/** Text of a member whose schema type is "number": the shortest decimal that reads back as the same
    double, laid out exactly as CPython's repr(float) (which json.dumps writes), so the Phase 0 Python
    tools reproduce canonical recipes byte for byte:
      - fixed notation when 1e-4 <= |x| < 1e16, always with a fractional part ("0.0", "136.0", "0.0001");
      - otherwise d[.ddd]e±XX with at least two exponent digits ("1e-05", "1.5e+16").
    -0.0 is written as "0.0" (it renders identically). Empty for NaN or infinity (never valid). */
std::string canonicalNumber (double x);

/** Text of a member whose schema type is "integer". */
std::string canonicalInteger (std::int64_t x);

/** Reads a JSON number lexeme as a double, correctly rounded (ties to even) by exact integer arithmetic,
    so every platform reads the same bits, subnormal values included (no C library conversion; libc++'s
    stream extraction fails on subnormals). A value below half the smallest subnormal reads as +-0.
    nullopt when the lexeme is not a JSON number or overflows. */
std::optional<double> parseDouble (std::string_view lexeme);

/** Reads a JSON number lexeme as an integer: exact for plain integers ("88200"); a lexeme with a
    fraction or exponent is accepted when its value is integral and within ±2^53 (JSON Schema 2020-12
    treats 88200.0 as an integer). nullopt otherwise. */
std::optional<std::int64_t> parseInteger (std::string_view lexeme);

} // namespace sv::recipe10
