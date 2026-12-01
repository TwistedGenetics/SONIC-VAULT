#pragma once
// Export profiles (schema/export-profiles, `export-profile/1.0`): turns a profile's proposed export block
// into ExportSettings. The facts and their verification status stay in the JSON; this reads only the
// export block, and refuses a profile whose format or values it does not know.
#include "sv/export/Planner.h"

#include <string>
#include <string_view>

namespace sv::exp {

struct ProfileInfo
{
    std::string id, version, name, kind, status, compatibility;
};

/** Applies a profile to `base` (pack metadata and anything the profile does not set are kept). */
Result<ExportSettings> settingsFromProfile (std::string_view profileJson, const ExportSettings& base, ProfileInfo* info = nullptr);

} // namespace sv::exp
