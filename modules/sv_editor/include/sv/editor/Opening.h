#pragma once
// What the editor opens for a sample (D-59, SV-ENG-007). No GUI code; reads the library database only.
#include "sv/editor/RecipeStore.h"
#include <cstdint>
#include <optional>
#include <vector>

namespace sv::editor {

/** For an original opened without naming a variation. */
enum class OpenRule
{
    newestVariation,        // as today: the virtual sample of it saved last, when there is one
    originalIsNew,          // always a new edit of the original; its variations are offered by name
};
/** The rule in force. originalIsNew waits for the owner's approval (D-59): built and tested, not switched on. */
inline constexpr OpenRule openRuleInForce = OpenRule::newestVariation;

struct Opening
{
    std::optional<std::int64_t> virtualId;           // the virtual sample to open; nothing: a new edit of the original
    std::vector<VirtualSampleRecord> variations;     // the original's virtual samples, the one saved last first, for a list of them
};
/** A virtual sample asked for by id opens as itself under either rule. Ones in Recently deleted are not in the list. */
Result<Opening> chooseOpening (db::Database& database, std::int64_t sourceSampleId, std::optional<std::int64_t> virtualId,
                               OpenRule rule = openRuleInForce);

} // namespace sv::editor
