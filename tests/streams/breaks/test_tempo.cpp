// Bars to BPM, typed and project tempo (BREAK-WORKFLOW-SPEC.md section 2; criteria T1 to T3).
#include "BreaksTestSupport.h"

using namespace svtest::breaks_;
using br::Fraction;
using br::TempoOrigin;
using svtest::exp::MockTree;
using sv::contracts::ItemRef;
using sv::contracts::NodeKind;

namespace {
std::string text (Fraction f) { return std::to_string (f.num) + "/" + std::to_string (f.den); }

/** MockTree has no tempo: this adds one to its song projects. */
class Projects final : public sv::contracts::CollectionStore
{
public:
    MockTree tree;
    std::map<std::int64_t, double> tempo;
    std::int64_t broken = -1;
    sv::Result<std::vector<sv::contracts::NodeId>> children (std::optional<sv::contracts::NodeId> p) const override { return tree.children (p); }
    sv::Result<std::vector<ItemRef>> items (sv::contracts::NodeId n) const override
    {
        if (n.value == broken) return sv::Error { "io_error", "cannot be read" };
        return tree.items (n);
    }
    sv::Result<sv::contracts::NodeInfo> info (sv::contracts::NodeId n) const override
    {
        auto i = tree.info (n);
        if (i && tempo.count (n.value)) i->tempoBpm = tempo.at (n.value);
        return i;
    }
};
} // namespace

TEST_CASE ("exact numbers: products that need more than 64 bits, halves, and refusal instead of wrapping", "[breaks][exact]")
{
    const std::int64_t big = 9007199254740993;      // 2^53 + 1: a double cannot hold it
    CHECK (br::roundedTimes (big, { 3, 1 }, br::Rounding::halfUp) == big * 3);
    CHECK (br::roundedTimes (big, { 1000000007, 1000000007 }, br::Rounding::halfUp) == big);    // the product has 83 bits
    CHECK (br::roundedTimes (5, { 1, 2 }, br::Rounding::halfUp) == 3);
    CHECK (br::roundedTimes (5, { 1, 2 }, br::Rounding::halfEven) == 2);
    CHECK (br::roundedTimes (7, { 1, 2 }, br::Rounding::halfEven) == 4);
    CHECK_FALSE (br::roundedTimes (big, { big, 1 }, br::Rounding::halfUp));
    CHECK_FALSE (br::times ({ big, 1 }, { big, 1 }));
    CHECK (br::times ({ big, 7 }, { 7, big }) == Fraction { 1, 1 });
    CHECK (br::less ({ big - 1, big }, { big, big + 1 }));
    CHECK_FALSE (br::fraction (1, 0));
    CHECK_FALSE (br::fraction (-1, 2));
    CHECK_FALSE (br::over ({ 1, 1 }, { 0, 1 }));
}

TEST_CASE ("bars to BPM: 2,000 regions equal to the reference, exactly (T1)", "[breaks][tempo]")
{
    svtest::TempDir tmp;
    const auto file = tmp.path / "bars.txt";
    {
        std::ofstream out (file);
        std::mt19937_64 r (73);
        for (int i = 0; i < 2000; ++i)
        {
            const int rate = rates[i % 6], bars = (int) between (r, 1, 64);
            const std::int64_t least = 240LL * bars * rate / br::maxBpm + 1, most = 240LL * bars * rate / br::minBpm;
            const auto start = between (r, 0, 1000000), n = between (r, least, most);
            const br::SourceRegion region { start, start + n, start + n + between (r, 0, 100), rate };
            const auto t = br::tempoFromBars (region, bars);
            REQUIRE (t.ok());
            REQUIRE (t->origin == TempoOrigin::source);
            REQUIRE (t->bars == bars);
            const auto beat = br::framesPerBeat (*t, rate);
            REQUIRE (beat);
            out << "bars " << rate << ' ' << n << ' ' << bars << " = " << text (t->bpm) << ' ' << text (*beat) << '\n';
        }
    }
    const auto rc = python ("check_exact.py", { sv::pathToUtf8 (file), "bars:2000" });
    if (! rc) SKIP ("python3 was not found when configuring");
    CHECK (*rc == 0);
}

TEST_CASE ("bars to BPM: a well-known loop, and what is refused (T2)", "[breaks][tempo]")
{
    // 2 bars in 124,518 frames at 44.1 kHz: 169.99... BPM, kept as a fraction
    auto t = br::tempoFromBars ({ 62264, 186782, 249036, 44100 }, 2);
    REQUIRE (t.ok());
    CHECK (br::bpmText (t->bpm) == "170.00");
    CHECK_FALSE (t->bpm == Fraction { 170, 1 });
    CHECK (br::framesPerBeat (*t, 44100) == br::fraction (124518, 8));

    const auto code = [] (const auto& r) { return r.ok() ? std::string ("ok") : r.error().code; };
    CHECK (code (br::tempoFromBars ({ 0, 100000, 100000, 44100 }, 0)) == br::errc::badBars);
    CHECK (code (br::tempoFromBars ({ 0, 100000, 100000, 44100 }, -1)) == br::errc::badBars);
    CHECK (code (br::tempoFromBars ({ 0, 100000000, 100000000, 44100 }, 65)) == br::errc::badBars);
    CHECK (code (br::tempoFromBars ({ 5, 5, 100, 44100 }, 1)) == br::errc::badRegion);
    CHECK (code (br::tempoFromBars ({ 9, 5, 100, 44100 }, 1)) == br::errc::badRegion);
    CHECK (code (br::tempoFromBars ({ -1, 50000, 100000, 44100 }, 1)) == br::errc::badRegion);
    CHECK (code (br::tempoFromBars ({ 0, 100001, 100000, 44100 }, 1)) == br::errc::badRegion);
    CHECK (code (br::tempoFromBars ({ 0, 100000, 100000, 7999 }, 1)) == br::errc::badRegion);
    CHECK (code (br::tempoFromBars ({ 0, 1000000, 1000000, 192001 }, 1)) == br::errc::badRegion);
    // the limits themselves: 20 BPM is 12 s a bar; one frame more is slower
    CHECK (code (br::tempoFromBars ({ 0, 529200, 529200, 44100 }, 1)) == "ok");
    CHECK (code (br::tempoFromBars ({ 0, 529201, 529201, 44100 }, 1)) == br::errc::badTempo);
    CHECK (code (br::tempoFromBars ({ 0, 999, 999, 44100 }, 1)) == br::errc::badTempo);
}

TEST_CASE ("typed tempo: read exactly, or refused (T2)", "[breaks][tempo]")
{
    const std::vector<std::pair<const char*, Fraction>> good { { "170", { 170, 1 } }, { "174.25", { 697, 4 } }, { "174.1", { 1741, 10 } },
        { "90.0001", { 900001, 10000 } }, { "020", { 20, 1 } }, { "999", { 999, 1 } }, { "20.0000", { 20, 1 } } };
    for (const auto& [s, f] : good)
    {
        INFO (s);
        auto t = br::typedTempo (s);
        REQUIRE (t.ok());
        CHECK (t->bpm == f);
        CHECK (t->origin == TempoOrigin::typed);
        CHECK (t->bars == 0);
    }
    for (const char* s : { "", " ", ".", "170.", ".5", "1e2", "-170", "+170", "170,5", "170 ", "nan", "0", "19.9999", "999.0001", "1000", "170.00001", "99999999999999999999" })
    {
        INFO ("'" << s << "'");
        auto t = br::typedTempo (s);
        REQUIRE_FALSE (t.ok());
        CHECK (t.error().code == br::errc::badTempo);
        CHECK_FALSE (t.error().message.empty());
    }
    CHECK (br::bpmText ({ 697, 4 }) == "174.25");
    CHECK (br::bpmText ({ 1741, 10 }) == "174.10");
    CHECK (br::bpmText ({ 399999, 2000 }) == "200.00");
    CHECK (br::bpmText ({ 170, 1 }, 0) == "170");
    CHECK (br::bpmText ({ 90, 1 }, 4) == "90.0000");
}

TEST_CASE ("project tempo: from the song project that holds the sample, never chosen between different ones", "[breaks][tempo]")
{
    Projects p;
    const auto group = p.tree.add ("Work", {}, NodeKind::group);
    const auto one = p.tree.add ("Dark Jungle Track 001", group, NodeKind::songProject);
    const auto drums = p.tree.add ("Drums", one), breaks = p.tree.add ("Breaks", drums);
    const auto two = p.tree.add ("Night Drive", group, NodeKind::songProject);
    const auto bare = p.tree.add ("Sketch", {}, NodeKind::songProject);
    const auto folder = p.tree.add ("Loose", {}, NodeKind::folder);
    const auto smart = p.tree.add ("All breaks", one, NodeKind::smartFolder);
    const ItemRef original { ItemRef::Kind::sample, 7 }, edited { ItemRef::Kind::virtualSample, 7 };
    p.tempo[one.value] = 170.0;
    p.tempo[two.value] = 174.1;
    p.tree.addItem (folder, original);
    p.tree.addItem (smart, original);

    auto none = br::projectTemposOf (p, { original });            // in no project; the smart folder does not count
    REQUIRE (none.ok());
    CHECK (none->tempos.empty());
    CHECK_FALSE (none->only());

    p.tree.addItem (breaks, edited);
    CHECK (br::projectTemposOf (p, { original })->tempos.empty());    // the edited sample is another item
    auto first = br::projectTemposOf (p, { original, edited });
    REQUIRE (first.ok());
    REQUIRE (first->only());
    CHECK (first->only()->bpm == Fraction { 170, 1 });
    CHECK (first->only()->origin == TempoOrigin::project);
    REQUIRE (first->only()->project);
    CHECK (first->only()->project->name == "Dark Jungle Track 001");
    CHECK (first->only()->project->id == one);

    p.tree.addItem (drums, edited);                                // twice in one project: one answer
    p.tree.addItem (two, original);
    p.tree.addItem (bare, original);
    auto both = br::projectTemposOf (p, { original, edited });
    REQUIRE (both.ok());
    REQUIRE (both->tempos.size() == 2);
    CHECK_FALSE (both->only());                                    // 170 and 174.1: a person chooses
    CHECK (both->tempos[1].bpm == Fraction { 1741, 10 });          // the binary number nearest to 174.1 is read as 174.1
    REQUIRE (both->withoutTempo.size() == 1);
    CHECK (both->withoutTempo[0].name == "Sketch");
    p.tempo[two.value] = 170.0;
    CHECK (br::projectTemposOf (p, { original, edited })->only());

    p.broken = breaks.value;                                       // an unreadable folder is an error, not "no project"
    p.tree.addItem (breaks, original);
    CHECK_FALSE (br::projectTemposOf (p, { ItemRef { ItemRef::Kind::sample, 99 } }).ok());

    sv::contracts::NodeInfo n;
    n.kind = NodeKind::folder;
    n.tempoBpm = 170;
    CHECK_FALSE (br::projectTempo (n).ok());
    n.kind = NodeKind::songProject;
    n.tempoBpm = std::nan ("");
    CHECK_FALSE (br::projectTempo (n).ok());
    n.tempoBpm = 5;                                                // the library allows it, a recipe does not
    CHECK (br::projectTempo (n).error().code == br::errc::badTempo);
}
