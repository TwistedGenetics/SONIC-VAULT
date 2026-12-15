#include "sv/virtual/VirtualSamples.h"
#include "sv/virtual/Organiser.h"
#include "sv/db/Database.h"
#include <string_view>

namespace sv::virt {

namespace {
std::string quote (std::string_view s) { return "“" + std::string (s) + "”"; }

/** Characters (code points) of UTF-8 text: the bytes that do not continue a character. */
std::size_t characters (std::string_view s)
{
    std::size_t n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++n;
    return n;
}

/** The label of the undo step: what changed, or "Edit" when several things did. */
std::string editLabel (const VirtualSampleEdit& e, const std::string& name)
{
    const int kinds = (e.name ? 1 : 0) + (e.rating ? 1 : 0) + (e.favourite ? 1 : 0) + (e.colour ? 1 : 0) + (e.notes ? 1 : 0);
    if (kinds > 1) return "Edit " + quote (name);
    if (e.name) return "Rename " + quote (name);
    if (e.rating) return (*e.rating && **e.rating > 0 ? "Rate " : "Clear the rating of ") + quote (name);
    if (e.favourite) return *e.favourite ? "Add " + quote (name) + " to favourites" : "Remove " + quote (name) + " from favourites";
    if (e.colour) return "Change the colour of " + quote (name);
    return "Edit the notes of " + quote (name);
}
} // namespace

Result<VirtualSampleInfo> virtualSampleInfo (db::Database& db, std::int64_t virtualId)
{
    try
    {
        auto st = db.prepare ("SELECT v.id, v.uuid, v.name, v.source_sample_id, COALESCE(s.filename, ''), v.variation_of_id, COALESCE(p.name, ''),"
                              " v.rating, v.favourite, v.colour, v.notes, v.trashed_at IS NOT NULL, v.created_at, v.updated_at,"
                              " (SELECT count(*) FROM virtual_recipe_history h WHERE h.virtual_id = v.id),"
                              " (SELECT count(*) FROM collection_items c WHERE c.virtual_id = v.id)"
                              " FROM virtual_samples v LEFT JOIN sample_files s ON s.id = v.source_sample_id"
                              " LEFT JOIN virtual_samples p ON p.id = v.variation_of_id WHERE v.id = ?1");
        st.bind (1, virtualId);
        if (! st.step()) return fail (errc::notFound, "No virtual sample with id " + std::to_string (virtualId) + ".");
        VirtualSampleInfo i;
        i.id = st.int64 (0);
        i.uuid = st.text (1);
        i.name = st.text (2);
        i.sourceSampleId = st.int64 (3);
        i.sourceFilename = st.text (4);
        i.variationOf = st.optInt (5);
        i.variationOfName = st.text (6);
        if (auto r = st.optInt (7); r && *r > 0) i.rating = (int) *r;
        i.favourite = st.int32 (8) != 0;
        i.colour = st.optText (9);
        i.notes = st.optText (10);
        i.trashed = st.int32 (11) != 0;
        i.createdAt = st.text (12);
        i.updatedAt = st.text (13);
        i.versions = st.int32 (14);
        i.references = st.int32 (15);
        return i;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<void> editVirtualSample (Organiser& organiser, const WriteGuard& guard, std::int64_t virtualId, const VirtualSampleEdit& edit)
{
    if (guard)
        if (auto why = guard()) return fail (errc::notAllowed, *why);
    auto& db = organiser.database();
    auto current = virtualSampleInfo (db, virtualId);
    if (! current) return current.error();
    if (current->trashed) return fail (errc::notAllowed, quote (current->name) + " is in Recently deleted. Put it back before changing it.");
    if (edit.empty()) return {};

    // Every value is checked before anything changes.
    std::optional<std::string> name;
    if (edit.name)
    {
        if (auto ok = organiser.checkName (*edit.name); ! ok) return ok.error();
        name = *edit.name;
    }
    std::optional<std::optional<int>> rating;
    if (edit.rating)
    {
        const auto r = *edit.rating;
        if (r && (*r < 0 || *r > 5)) return fail (errc::invalidArgument, "A rating is 1 to 5 stars (0 clears it).");
        rating = r && *r > 0 ? r : std::optional<int> {};
    }
    std::optional<std::optional<std::string>> colour;
    if (edit.colour)
    {
        if (*edit.colour)
        {
            auto c = normaliseColour (**edit.colour);
            if (! c) return fail (errc::invalidArgument, "A colour is written #RRGGBB.");
            colour = std::optional<std::string> (*c);
        }
        else colour = std::optional<std::string> {};
    }
    std::optional<std::optional<std::string>> notes;
    if (edit.notes)
    {
        if (*edit.notes && ! (*edit.notes)->empty())
        {
            if (characters (**edit.notes) > maxDescriptionLength)
                return fail (errc::invalidArgument, "Notes can be up to " + std::to_string (maxDescriptionLength) + " characters.");
            notes = *edit.notes;
        }
        else notes = std::optional<std::string> {};
    }

    return organiser.record (editLabel (edit, current->name), [&] (ChangeRecorder& rec) -> Result<void>
    {
        rec.touch ("virtual_samples", virtualId);
        // Only the members given; a value equal to the current one writes the same value (no change recorded).
        if (name) db.prepare ("UPDATE virtual_samples SET name = ?1 WHERE id = ?2").bind (1, *name).bind (2, virtualId).exec();
        if (rating) db.prepare ("UPDATE virtual_samples SET rating = ?1 WHERE id = ?2").bindOpt (1, *rating).bind (2, virtualId).exec();
        if (edit.favourite) db.prepare ("UPDATE virtual_samples SET favourite = ?1 WHERE id = ?2").bind (1, *edit.favourite ? 1 : 0).bind (2, virtualId).exec();
        if (colour) db.prepare ("UPDATE virtual_samples SET colour = ?1 WHERE id = ?2").bindOpt (1, *colour).bind (2, virtualId).exec();
        if (notes) db.prepare ("UPDATE virtual_samples SET notes = ?1 WHERE id = ?2").bindOpt (1, *notes).bind (2, virtualId).exec();
        return {};
    });
}

} // namespace sv::virt
