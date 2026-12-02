#include "sv/virtual/Showcase.h"
#include "sv/virtual/Icons.h"
#include "sv/search/SmartQuery.h"

namespace sv::virt {

Result<ShowcaseOrganisation> seedShowcaseOrganisation (Organiser& o, const std::vector<std::int64_t>& breaks, const std::vector<std::int64_t>& pool,
                                                       const std::filesystem::path& userIconFolder, const std::filesystem::path& iconFolder)
{
    if (breaks.size() != 6) return fail (errc::invalidArgument, "The showcase's Breaks folder holds exactly six samples.");
    if (pool.size() < 148) return fail (errc::invalidArgument, "The showcase needs at least 148 other samples.");
    // The mockups' colours (design/tokens/modular-dark.json).
    const std::string teal = "#33B9A9", sky = "#6BBBF3", amber = "#F2AE45", violet = "#A596F5", gold = "#D9C46A", ink3 = "#A2A9B6";
    ShowcaseOrganisation s;
    auto node = [&] (NodeId& out, NodeKind kind, const std::string& name, std::optional<NodeId> parent, const char* icon,
                     std::optional<std::string> colour) -> Result<void>
    {
        NewNode n;
        n.kind = kind;
        n.name = name;
        n.parent = parent;
        n.colour = colour;
        if (icon)
        {
            auto id = o.builtinIcon (icon);
            if (! id) return id.error();
            n.iconId = *id;
        }
        auto r = o.create (n);
        if (! r) return r.error();
        out = *r;
        return {};
    };
    std::size_t next = 0;
    auto fill = [&] (NodeId folder, std::size_t count) -> Result<void>
    {
        std::vector<ItemRef> refs;
        for (std::size_t i = 0; i < count; ++i) refs.push_back ({ ItemRef::Kind::sample, pool[(next + i) % pool.size()] });
        next = (next + count) % pool.size();
        auto added = o.addItems (folder, refs);
        if (! added) return added.error();
        return {};
    };
    auto customIcon = [&] (NodeId target, const char* file) -> Result<void>
    {
        auto icon = importIcon (o, userIconFolder / file, iconFolder);
        if (! icon) return icon.error();
        return o.setIcon (target, icon->iconId);
    };
#define SV_TRY(x) do { auto r_ = (x); if (! r_) return r_.error(); } while (false)
    SV_TRY (node (s.myProjects, NodeKind::group, "My projects", std::nullopt, nullptr, std::nullopt));
    SV_TRY (node (s.darkJungle, NodeKind::songProject, "Dark Jungle Track 001", s.myProjects, "ui.song-project", teal));
    SV_TRY (node (s.drums, NodeKind::folder, "Drums", s.darkJungle, "category.drums", sky));
    SV_TRY (node (s.kicks, NodeKind::folder, "Kicks", s.drums, "category.drums.kick", sky));
    SV_TRY (fill (s.kicks, 7));
    SV_TRY (node (s.snares, NodeKind::folder, "Snares", s.drums, "category.drums.snare", sky));
    SV_TRY (fill (s.snares, 9));
    SV_TRY (node (s.breaks, NodeKind::folder, "Breaks", s.drums, "category.loop", teal));
    {
        std::vector<ItemRef> refs;
        for (auto id : breaks) refs.push_back ({ ItemRef::Kind::sample, id });
        SV_TRY (o.addItems (s.breaks, refs));
    }
    SV_TRY (o.setDescription (s.breaks, std::string ("Chopped and full breaks for the 174 version.")));
    SV_TRY (node (s.bass, NodeKind::folder, "Bass", s.darkJungle, "category.bass", amber));
    SV_TRY (node (s.reese, NodeKind::folder, "Reese", s.bass, nullptr, std::nullopt));
    SV_TRY (fill (s.reese, 5));
    SV_TRY (node (s.subs, NodeKind::folder, "Subs", s.bass, "category.bass.sub", amber));
    SV_TRY (fill (s.subs, 3));
    SV_TRY (node (s.atmospheres, NodeKind::folder, "Atmospheres", s.darkJungle, nullptr, std::nullopt));
    SV_TRY (customIcon (s.atmospheres, "user-record.png"));
    SV_TRY (fill (s.atmospheres, 1));
    SV_TRY (node (s.speedGarage, NodeKind::songProject, "Speed Garage Track 002", s.myProjects, "ui.song-project", violet));
    {
        NodeId beats, organ;
        SV_TRY (node (beats, NodeKind::folder, "Beats", s.speedGarage, "category.drums", sky));
        SV_TRY (fill (beats, 8));
        SV_TRY (node (organ, NodeKind::folder, "Organ bass", s.speedGarage, "category.bass", amber));
        SV_TRY (fill (organ, 6));
    }
    SV_TRY (o.setCollapsed (s.speedGarage, true));
    SV_TRY (node (s.liveSets, NodeKind::group, "Live sets", s.myProjects, "ui.group", ink3));
    const auto collectionKind = o.capabilities().collectionKind ? NodeKind::collection : NodeKind::folder;
    SV_TRY (node (s.rollers, collectionKind, "Rollers set", s.liveSets, "ui.collection", gold));
    SV_TRY (fill (s.rollers, 18));
    SV_TRY (node (s.warmUp, collectionKind, "Warm-up set", s.liveSets, nullptr, std::nullopt));
    SV_TRY (customIcon (s.warmUp, "user-cassette.png"));
    SV_TRY (fill (s.warmUp, 12));
    SV_TRY (node (s.packProjects, NodeKind::group, "Sample pack projects", std::nullopt, nullptr, std::nullopt));
    SV_TRY (node (s.tgJungle, NodeKind::packProject, "TG Jungle Vol. 1", s.packProjects, "ui.pack-project", amber));
    {
        NodeId a, b, c;
        SV_TRY (node (a, NodeKind::folder, "Reese Bass", s.tgJungle, "category.bass", amber));
        SV_TRY (fill (a, 60));
        SV_TRY (node (b, NodeKind::folder, "Sub Bass", s.tgJungle, "category.bass.sub", amber));
        SV_TRY (fill (b, 40));
        SV_TRY (node (c, NodeKind::folder, "Breakbeats", s.tgJungle, "category.loop", teal));
        SV_TRY (fill (c, 48));
    }
    SV_TRY (o.setCollapsed (s.tgJungle, true));
    SV_TRY (node (s.smartFolders, NodeKind::group, "Smart folders", std::nullopt, nullptr, std::nullopt));
    search::SmartQuery breaksQuery;
    breaksQuery.text = "breaks 165-180";
    auto sb = o.createSmartFolder ("Breaks 165\xE2\x80\x93" "180 BPM", s.smartFolders, breaksQuery);
    if (! sb) return sb.error();
    s.smartBreaks = *sb;
    search::SmartQuery bassQuery;
    bassQuery.categories = { "bass" };
    bassQuery.pitchClass = 6;
    auto sbass = o.createSmartFolder ("Bass in F#", s.smartFolders, bassQuery);
    if (! sbass) return sbass.error();
    s.smartBass = *sbass;
    for (auto id : { s.smartBreaks, s.smartBass })
    {
        SV_TRY (o.setIcon (id, *o.builtinIcon ("ui.smart")));
        SV_TRY (o.setColour (id, sky));
    }
#undef SV_TRY
    return s;
}

} // namespace sv::virt
