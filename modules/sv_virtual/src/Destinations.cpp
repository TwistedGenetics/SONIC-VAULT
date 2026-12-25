#include "sv/virtual/Destinations.h"
#include "Internal.h"
#include "sv/db/Database.h"
#include "sv/core/Json.h"
#include "sv/export/Unicode.h"
#include <algorithm>
#include <cstdint>
#include <set>
#include <unordered_map>

namespace sv::virt {

namespace {
constexpr const char* recentKey = "recent_destinations";

/** Every node that can be reached from the top, read with one query, in display order. */
struct Tree
{
    struct Node
    {
        NodeInfo info;                       // position, description, tempo and key are not read
        std::size_t parent = none;
        std::vector<std::size_t> kids;       // in user order
        int depth = 0;                       // 0: not reached
        Area area = Area::collections;
        NodeKind top = NodeKind::folder;     // the kind of its top node
        bool inPack = false;                 // inside a pack project
        std::string display;
    };
    static constexpr std::size_t none = (std::size_t) -1;
    std::vector<Node> nodes;
    std::vector<std::size_t> order;          // the reached ones
    std::unordered_map<std::int64_t, std::size_t> byId;

    std::string pathOf (std::size_t i) const
    {
        std::vector<const std::string*> up;
        for (auto p = nodes[i].parent; p != none; p = nodes[p].parent) up.push_back (&nodes[p].display);
        std::string out;
        for (auto it = up.rbegin(); it != up.rend(); ++it) out += (out.empty() ? "" : " \u203A ") + **it;
        return out;
    }
    DestinationRow row (std::size_t i) const
    {
        const auto& n = nodes[i];
        return { n.info.id, n.info.kind, n.area, n.display, pathOf (i), holdsItems (n.info.kind), n.info.icon };
    }
};

Result<Tree> readTree (db::Database& db)
{
    Tree t;
    std::vector<std::size_t> roots;
    auto st = db.prepare ("SELECT n.id, n.parent_id, n.kind, n.name, n.uuid, n.colour, n.collapsed, n.icon_id, i.kind, i.builtin_key, i.sha256"
                          " FROM collection_nodes n LEFT JOIN icons i ON i.id = n.icon_id WHERE n.trashed_at IS NULL ORDER BY n.sort_key, n.id");
    while (st.step())
    {
        Tree::Node n;
        n.info.id = { st.int64 (0) };
        if (auto p = st.optInt (1)) n.info.parent = NodeId { *p };
        const auto kind = nodeKindFromString (st.text (2));
        if (! kind) return fail (errc::damaged, "Node " + std::to_string (st.int64 (0)) + " has a kind this version does not know: " + st.text (2));
        n.info.kind = *kind;
        n.info.name = st.text (3);
        n.info.uuid = st.text (4);
        n.info.colour = st.optText (5);
        n.info.collapsed = st.int32 (6) != 0;
        if (auto icon = st.optInt (7))
        {
            const bool custom = st.text (8) == "custom";
            n.info.icon = IconRef { custom ? IconRef::Kind::custom : IconRef::Kind::builtin, *icon, custom ? st.text (10) : st.text (9) };
        }
        t.byId.emplace (n.info.id.value, t.nodes.size());
        t.nodes.push_back (std::move (n));
    }
    for (std::size_t i = 0; i < t.nodes.size(); ++i)
    {
        auto& n = t.nodes[i];
        if (! n.info.parent) { roots.push_back (i); continue; }
        if (auto p = t.byId.find (n.info.parent->value); p != t.byId.end()) { n.parent = p->second; t.nodes[p->second].kids.push_back (i); }
    }
    // Names beside each other that are the same get "(1)", "(2)" (NodeLabel).
    auto label = [&] (const std::vector<std::size_t>& siblings)
    {
        std::unordered_map<std::string, int> same, place;
        std::vector<std::string> keys;
        for (auto i : siblings) { keys.push_back (detail::siblingNameKey (t.nodes[i].info.name)); ++same[keys.back()]; }
        for (std::size_t k = 0; k < siblings.size(); ++k)
        {
            auto& n = t.nodes[siblings[k]];
            n.display = n.info.name;
            if (same[keys[k]] > 1) n.display += " (" + std::to_string (++place[keys[k]]) + ")";
        }
    };
    label (roots);
    // From the top down. Every node has one parent, so none is met twice, and a loop has no way in from the top.
    std::vector<std::size_t> left (roots.rbegin(), roots.rend());
    while (! left.empty())
    {
        const auto i = left.back();
        left.pop_back();
        auto& n = t.nodes[i];
        const auto* p = n.parent == Tree::none ? nullptr : &t.nodes[n.parent];
        n.depth = p ? p->depth + 1 : 1;
        n.top = p ? p->top : n.info.kind;
        n.inPack = p && (p->inPack || p->info.kind == NodeKind::packProject);
        n.area = n.inPack || n.info.kind == NodeKind::packProject ? Area::packBuilder : n.top == NodeKind::group ? Area::groups : Area::collections;
        t.order.push_back (i);
        label (n.kids);
        left.insert (left.end(), n.kids.rbegin(), n.kids.rend());
    }
    return t;
}

/** Text as it is searched: accents and other combining marks dropped, case folded. */
std::string searchKey (std::string_view text)
{
    std::u32string out;
    for (const char32_t c : exp::unicode::nfd (exp::unicode::caseFold (exp::unicode::nfd (exp::unicode::decode (text)))))
        if (exp::unicode::combiningClass (c) == 0) out += c;
    return exp::unicode::encode (out);
}

std::vector<std::string> searchWords (std::string_view search)
{
    std::set<std::string> words;
    std::string word;
    for (const char c : searchKey (search) + " ")
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { if (! word.empty()) words.insert (word); word.clear(); }
        else word += c;
    words.erase ("\u203A");                  // a path as shown can be typed or pasted
    words.erase ("/");
    return { words.begin(), words.end() };
}

std::vector<std::string> storedRecent (db::Database& db)
{
    std::vector<std::string> out;
    const auto parsed = json::parse (db.scalarText (std::string ("SELECT COALESCE((SELECT value FROM app_meta WHERE key = '") + recentKey + "'), '[]')"));
    if (! parsed || ! parsed->isArray()) return out;          // damaged: as if nothing was used yet
    for (const auto& v : parsed->items()) if (v.isString() && out.size() < maxRecentDestinations) out.push_back (v.asString());
    return out;
}
} // namespace

Result<Area> areaOf (const Organiser& o, NodeId id)
{
    try
    {
        std::set<std::int64_t> seen;
        std::optional<std::int64_t> at = id.value;
        std::optional<NodeKind> top;
        while (at)
        {
            if (! seen.insert (*at).second) return fail (errc::damaged, "The folder tree contains a loop at node " + std::to_string (*at) + ".");
            auto st = o.database().prepare ("SELECT kind, parent_id FROM collection_nodes WHERE id = ?1 AND trashed_at IS NULL");
            st.bind (1, *at);
            if (! st.step()) return fail (errc::notFound, "No folder or group with id " + std::to_string (*at) + ".");
            top = nodeKindFromString (st.text (0));
            if (! top) return fail (errc::damaged, "Node " + std::to_string (*at) + " has a kind this version does not know: " + st.text (0));
            if (*top == NodeKind::packProject) return Area::packBuilder;
            at = st.optInt (1);
        }
        return *top == NodeKind::group ? Area::groups : Area::collections;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<std::vector<AreaRow>> areaTree (const Organiser& o, Area area)
{
    try
    {
        auto t = readTree (o.database());
        if (! t) return t.error();
        std::vector<AreaRow> out;
        auto add = [&] (std::size_t i, int depth, bool topRow)
        {
            const auto& n = t->nodes[i];
            AreaRow r;
            r.id = n.info.id;
            if (! topRow && n.parent != Tree::none) r.parent = t->nodes[n.parent].info.id;
            r.depth = depth;
            r.kind = n.info.kind;
            r.uuid = n.info.uuid;
            r.name = n.display;
            if (topRow) r.pathText = t->pathOf (i);
            r.area = n.area;
            r.elsewhere = n.area != area;
            r.collapsed = n.info.collapsed;
            r.hasChildren = ! n.kids.empty();
            r.colour = n.info.colour;
            r.icon = n.info.icon;
            out.push_back (std::move (r));
        };
        int packDepth = 0;                                    // of the pack project whose content is being listed
        for (const auto i : t->order)
        {
            const auto& n = t->nodes[i];
            switch (area)
            {
                case Area::groups:
                    if (n.top == NodeKind::group) add (i, n.depth, n.depth == 1);
                    break;
                case Area::collections:
                    if (n.top != NodeKind::group && n.top != NodeKind::packProject) add (i, n.depth, n.depth == 1);
                    break;
                case Area::packBuilder:
                    if (n.info.kind == NodeKind::packProject && ! n.inPack) { packDepth = n.depth; add (i, 1, true); }
                    else if (n.inPack) add (i, n.depth - packDepth + 1, false);
                    break;
            }
        }
        if (area == Area::collections)
            for (const auto i : t->order)
                if (t->nodes[i].info.kind == NodeKind::collection && t->nodes[i].area == Area::groups) add (i, 1, true);
        return out;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

std::vector<std::size_t> findRows (const std::vector<AreaRow>& rows, std::string_view search)
{
    std::vector<std::size_t> out;
    const auto words = searchWords (search);
    if (words.empty()) return out;
    std::vector<std::vector<bool>> inside;                     // by depth: the words the row and what it is inside have
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const auto depth = (std::size_t) std::max (1, rows[i].depth);
        inside.resize (std::min (inside.size(), depth - 1));
        std::vector<bool> has = inside.empty() ? std::vector<bool> (words.size(), false) : inside.back();
        const auto key = searchKey (rows[i].name), where = rows[i].pathText.empty() ? std::string() : searchKey (rows[i].pathText);
        bool own = false;
        for (std::size_t w = 0; w < words.size(); ++w)
        {
            if (key.find (words[w]) != std::string::npos) { own = true; has[w] = true; }
            else if (where.find (words[w]) != std::string::npos) has[w] = true;
        }
        if (own && std::find (has.begin(), has.end(), false) == has.end()) out.push_back (i);
        inside.push_back (std::move (has));
    }
    return out;
}

std::vector<PlaceRow> placeRows (const std::vector<AreaRow>& rows, std::string_view search)
{
    const auto words = searchWords (search);
    std::vector<int> match (rows.size(), -1);                  // -1: not shown
    struct Above { std::size_t index; std::vector<bool> has; };
    std::vector<Above> way;                                    // by depth: the words that a row and what it is inside have
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const bool shown = rows[i].kind != NodeKind::smartFolder;
        if (words.empty()) { if (shown) match[i] = 0; continue; }
        way.resize (std::min (way.size(), (std::size_t) std::max (1, rows[i].depth) - 1));
        Above here { i, way.empty() ? std::vector<bool> (words.size(), false) : way.back().has };
        const auto key = searchKey (rows[i].name), where = rows[i].pathText.empty() ? std::string() : searchKey (rows[i].pathText);
        std::size_t own = 0;
        for (std::size_t w = 0; w < words.size(); ++w)
        {
            if (key.find (words[w]) != std::string::npos) { ++own; here.has[w] = true; }
            else if (where.find (words[w]) != std::string::npos) here.has[w] = true;
        }
        if (shown && std::find (here.has.begin(), here.has.end(), false) == here.has.end())
        {
            match[i] = own == words.size() ? 3 : own > 0 ? 2 : 1;
            for (const auto& above : way) match[above.index] = std::max (match[above.index], 0);
        }
        way.push_back (std::move (here));
    }
    std::vector<PlaceRow> out;
    for (std::size_t i = 0; i < rows.size(); ++i) if (match[i] >= 0) out.push_back ({ i, match[i] });
    return out;
}

Result<std::vector<NodeId>> unreachableNodes (const Organiser& o)
{
    try
    {
        auto t = readTree (o.database());
        if (! t) return t.error();
        std::vector<NodeId> out;
        for (const auto& n : t->nodes) if (n.depth == 0) out.push_back (n.info.id);
        return out;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<std::vector<DestinationRow>> destinations (const Organiser& o, std::string_view search, std::size_t limit)
{
    try
    {
        auto t = readTree (o.database());
        if (! t) return t.error();
        auto words = searchWords (search);
        if (words.size() > 64) return fail (errc::invalidArgument, "Search for at most 64 words.");
        const std::uint64_t all = words.size() == 64 ? ~std::uint64_t (0) : (std::uint64_t (1) << words.size()) - 1;
        // For each node, which words its own name has, and which it has with everything it is inside (its parent comes first).
        std::vector<std::uint64_t> here (t->nodes.size(), 0);
        struct Found { int rank; int area; std::size_t node; };
        std::vector<Found> found;
        for (const auto i : t->order)
        {
            const auto& n = t->nodes[i];
            std::uint64_t own = 0;
            if (! words.empty())
            {
                const auto key = searchKey (n.display);
                for (std::size_t w = 0; w < words.size(); ++w) if (key.find (words[w]) != std::string::npos) own |= std::uint64_t (1) << w;
            }
            here[i] = own | (n.parent == Tree::none ? 0 : here[n.parent]);
            if (here[i] == all && n.info.kind != NodeKind::smartFolder) found.push_back ({ own == all ? 0 : own != 0 ? 1 : 2, (int) n.area, i });
        }
        std::stable_sort (found.begin(), found.end(), [] (const Found& a, const Found& b) { return a.rank != b.rank ? a.rank < b.rank : a.area < b.area; });
        if (found.size() > limit) found.resize (limit);
        std::vector<DestinationRow> out;
        out.reserve (found.size());
        for (const auto& f : found) out.push_back (t->row (f.node));
        return out;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<void> checkDestination (const Organiser& o, const Destination& d)
{
    if (d.node.has_value() == d.create.has_value()) return fail (errc::invalidArgument, "Choose one place: a folder that exists, or a new one.");
    if (d.node)
    {
        auto n = o.node (*d.node);
        if (! n) return n.error();
        if (n->kind == NodeKind::group) return fail (errc::notAllowed, "\u201c" + n->name + "\u201d is a divider: it holds folders, not samples. Choose a folder in it, or make one.");
        if (! holdsItems (n->kind)) return fail (errc::notAllowed, "\u201c" + n->name + "\u201d is a smart folder: it fills itself from its rules.");
        return {};
    }
    const auto& create = *d.create;
    if (create.names.empty()) return fail (errc::invalidArgument, "Give the new folder a name.");
    for (const auto& name : create.names) if (auto r = o.checkName (name); ! r) return r;
    int depth = 0;
    if (! create.parent)
    {
        if (create.names.size() < 2) return fail (errc::notAllowed, "A divider holds folders, not samples. Name a folder in \u201c" + create.names.front() + "\u201d as well.");
    }
    else
    {
        auto p = o.node (*create.parent);
        if (! p) return p.error();
        if (! childAllowed (p->kind, NodeKind::folder)) return fail (errc::notAllowed, "A folder cannot be made inside \u201c" + p->name + "\u201d.");
        auto at = o.depth (*create.parent);
        if (! at) return at.error();
        depth = *at;
    }
    if (create.names.size() > (std::size_t) (maxDepth - std::min (depth, maxDepth)))
        return fail (errc::depthLimit, "Folders can be nested up to " + std::to_string (maxDepth) + " levels deep.");
    return {};
}

Result<NodeId> openDestination (Organiser& o, const Destination& d)
{
    if (auto r = checkDestination (o, d); ! r) return r.error();
    if (d.node) return *d.node;
    const auto& names = d.create->names;
    std::optional<NodeId> at = d.create->parent;
    auto made = o.batch ("New folder \u201c" + names.back() + "\u201d", [&]() -> Result<void>
    {
        for (const auto& name : names)
        {
            NewNode n;
            n.kind = at ? NodeKind::folder : NodeKind::group;
            n.name = name;
            n.parent = at;
            auto r = o.create (n);
            if (! r) return r.error();
            at = *r;
        }
        return {};
    });
    if (! made) return made.error();
    return *at;
}

Result<void> rememberDestination (Organiser& o, NodeId id)
{
    if (auto r = checkDestination (o, { id, {} }); ! r) return r;
    auto n = o.node (id);
    if (! n) return n.error();
    try
    {
        auto& db = o.database();
        db::Transaction t (db);
        auto list = json::Value::array();
        list.push (n->uuid);
        std::size_t kept = 1;
        for (const auto& uuid : storedRecent (db))
            if (uuid != n->uuid && kept < maxRecentDestinations && o.findByUuid (uuid)) { list.push (uuid); ++kept; }
        db.prepare ("INSERT INTO app_meta (key, value) VALUES (?1, ?2) ON CONFLICT (key) DO UPDATE SET value = excluded.value").bind (1, recentKey).bind (2, json::write (list)).exec();
        t.commit();
        return {};
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

Result<std::vector<DestinationRow>> recentDestinations (const Organiser& o)
{
    try
    {
        const auto uuids = storedRecent (o.database());
        std::vector<DestinationRow> out;
        if (uuids.empty()) return out;
        auto t = readTree (o.database());
        if (! t) return t.error();
        std::unordered_map<std::string, std::size_t> byUuid;
        for (const auto i : t->order) byUuid.emplace (t->nodes[i].info.uuid, i);
        for (const auto& uuid : uuids)
            if (auto at = byUuid.find (uuid); at != byUuid.end() && holdsItems (t->nodes[at->second].info.kind)) out.push_back (t->row (at->second));
        return out;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

} // namespace sv::virt
