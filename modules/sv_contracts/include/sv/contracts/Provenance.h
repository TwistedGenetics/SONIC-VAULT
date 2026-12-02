#pragma once
// Contract C5, provenance/1.0: how automatic values are recorded and how they meet the user's values.
// Provider: the lead (Phase 1: `assertions`, `sample_attributes`, `sample_labels`; sv_library's
// resolution). Consumers: Stream D (ML and DSP methods), Stream E, Stream B (smart folders read values).
//
// Guarantees:
// - Every automatic value is an Assertion: a subject, a value, an automatic source, a confidence in
//   [0, 1] (or none), the producing method's version from the method-version register ("name/version"),
//   and its evidence (a JSON object).
// - User data wins (AGENTS.md rule 4, Phase 1 I-7): an automatic value never replaces a resolved value
//   whose source is user_confirmed or user_override, nor one that is locked or rejected. That rule is
//   automaticMayReplace() below; consumers do not change it, they add methods (new register rows).
// - Source names are exactly the database's text values (the CHECK constraints of schema 1).
//
// Header-only; depends only on the standard library.
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>

namespace sv::contracts {

inline constexpr const char* provenanceContractVersion = "provenance/1.0";

/** Where a value came from. `fused` is the resolver's own result (sample_attributes, sample_labels);
    it is never an assertion's source. */
enum class ValueSource { filename, folder, embedded, dsp, ai, fused, userConfirmed, userOverride };

constexpr std::string_view sourceName (ValueSource s) noexcept
{
    switch (s)
    {
        case ValueSource::filename:      return "filename";
        case ValueSource::folder:        return "folder";
        case ValueSource::embedded:      return "embedded";
        case ValueSource::dsp:           return "dsp";
        case ValueSource::ai:            return "ai";
        case ValueSource::fused:         return "fused";
        case ValueSource::userConfirmed: return "user_confirmed";
        case ValueSource::userOverride:  return "user_override";
    }
    return {};
}

constexpr std::optional<ValueSource> sourceFromName (std::string_view name) noexcept
{
    for (auto s : { ValueSource::filename, ValueSource::folder, ValueSource::embedded, ValueSource::dsp, ValueSource::ai,
                    ValueSource::fused, ValueSource::userConfirmed, ValueSource::userOverride })
        if (sourceName (s) == name) return s;
    return std::nullopt;
}

constexpr bool isUserSource (ValueSource s) noexcept { return s == ValueSource::userConfirmed || s == ValueSource::userOverride; }

/** An automatic value, as a producer submits it (stored in `assertions`). */
struct Assertion
{
    std::string subject;                     // attribute key (attribute_defs.key), or "label"
    std::optional<std::string> taxonSlug;    // subject "label": the taxonomy slug ("drums.kick")
    std::optional<std::string> valueText;
    std::optional<double> valueNum;
    ValueSource source = ValueSource::dsp;   // filename, folder, embedded, dsp or ai
    std::optional<double> confidence;        // calibrated, [0, 1]; none when the method gives none
    std::string producer;                    // method version, "name/version" (method-version register)
    std::string evidenceJson;                // a JSON object, or empty
};

/** Why an assertion cannot be stored as an automatic value, or empty when it can. Checks the shape
    only (not the producer's presence in the register, which is a review rule). */
inline std::string assertionViolation (const Assertion& a)
{
    if (a.subject.empty()) return "subject is empty";
    if (a.subject == "label" && (! a.taxonSlug || a.taxonSlug->empty())) return "a label assertion needs a taxonomy slug";
    if (a.subject != "label" && a.taxonSlug) return "only label assertions carry a taxonomy slug";
    if (a.subject != "label" && ! a.valueText && ! a.valueNum) return "no value";
    if (isUserSource (a.source)) return "an automatic assertion cannot have a user source";
    if (a.source == ValueSource::fused) return "fused is the resolver's result, not an assertion source";
    if (a.confidence && ! (*a.confidence >= 0.0 && *a.confidence <= 1.0)) return "confidence outside [0, 1]";
    const auto slash = a.producer.find ('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 == a.producer.size()) return "producer is not a method version (name/version)";
    if (! a.evidenceJson.empty() && a.evidenceJson.front() != '{') return "evidence is not a JSON object";
    return {};
}

/** The state of the value currently resolved for a subject (sample_attributes or sample_labels row). */
struct ResolvedState
{
    ValueSource source = ValueSource::fused;
    bool locked = false;
    bool rejected = false;   // sample_labels.state = 'rejected': the user removed it; never re-added
};

/** The resolution rule: true only when an automatic value may replace the resolved one. */
constexpr bool automaticMayReplace (const ResolvedState& current) noexcept
{
    return ! isUserSource (current.source) && ! current.locked && ! current.rejected;
}

} // namespace sv::contracts
