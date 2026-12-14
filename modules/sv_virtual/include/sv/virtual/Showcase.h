#pragma once
// The example organisation drawn in the approved mockups (design/organisation/png, D-34), built through the
// Organiser. For the organisation screenshots and the side-by-side comparisons with the mockups only: the
// application calls it in its screenshot mode on a scratch database, never on a person's library.
#include "sv/virtual/Organiser.h"
#include <filesystem>
#include <vector>

namespace sv::virt {

struct ShowcaseOrganisation
{
    NodeId myProjects, darkJungle, drums, kicks, snares, breaks, bass, reese, subs, atmospheres, speedGarage,
           liveSets, rollers, warmUp, packProjects, tgJungle, smartFolders, smartBreaks, smartBass;
};

/** Builds the mockups' tree with their names, icons, colours, collapsed state and item counts:
    My projects › Dark Jungle Track 001 (Drums › Kicks 7, Snares 9, Breaks 6; Bass › Reese 5, Subs 3;
    Atmospheres 1), Speed Garage Track 002 (14, collapsed), Live sets › Rollers set 18, Warm-up set 12;
    Sample pack projects › TG Jungle Vol. 1 (148, collapsed); Smart folders › Breaks 165–180 BPM,
    Bass in F#. `breaks` are the six samples of Breaks, in order; the other items are taken from `pool`
    (at least 148 distinct samples). The two custom icons are imported (and re-encoded) from
    userIconFolder (user-record.png, user-cassette.png) into iconFolder. */
Result<ShowcaseOrganisation> seedShowcaseOrganisation (Organiser& organiser, const std::vector<std::int64_t>& breaks,
                                                       const std::vector<std::int64_t>& pool, const std::filesystem::path& userIconFolder,
                                                       const std::filesystem::path& iconFolder);

} // namespace sv::virt
