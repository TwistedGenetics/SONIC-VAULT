// Pack QA (F-21): every check with planted failures, on plans and on written packs; a clean pack gives no
// findings (F-21: no false reports); and the checks never change anything (sources and the pack are
// compared byte for byte before and after). Second part: metadata checks, and content checks from the
// catalogue's Phase 1 measurements (planted as catalogue values here; nothing is measured by QA).
#include "ExportTestSupport.h"
#include "SourceGuard.h"
#include "sv/export/PackQa.h"

#include "sv/core/Json.h"

#include <catch2/catch_test_macros.hpp>
#include <set>

using namespace svtest::exp;

namespace {

QaTarget profileTarget (const char* id)
{
    auto t = qaTargetFromProfile (readBytes (svtest::sourceDir() / "schema/export-profiles" / (std::string (id) + ".json")));
    REQUIRE (t.ok());
    return *t;
}

std::vector<const QaFinding*> findings (const QaReport& r, QaCheck c, const std::string& target = "*")
{
    std::vector<const QaFinding*> out;
    for (const auto& f : r.findings)
        if (f.check == c && (target == "*" || f.target == target)) out.push_back (&f);
    return out;
}

std::string describe (const QaReport& r)
{
    std::string s;
    for (const auto& f : r.findings)
        s += std::string (qaCheckName (f.check)) + " [" + f.target + "] " + f.path + ": " + f.reason + "\n";
    return s;
}

struct Fixture
{
    svtest::TempDir tmp;
    fs::path lib, out;
    MockTree tree;
    MockCatalogue cat;
    NodeId root;
    std::int64_t nextId = 1;
    std::optional<SourceGuard> sources;   // rule 1: hashed again when the fixture goes; add() is the fixture writing its own sources

    Fixture()
    {
        lib = tmp.path / "library";
        out = tmp.path / "out";
        fs::create_directories (out);
        root = tree.add ("QA Pack", {}, NodeKind::packProject);
        fs::create_directories (lib);
        sources.emplace (lib);
    }
    ItemRef add (NodeId node, const std::string& file, const std::vector<float>& data, int rate = 44100, int channels = 1, svtest::WavOptions o = {})
    {
        const auto path = lib / sv::utf8ToPath (file);
        svtest::writeWav (path, data, rate, channels, o);
        sources->accept();
        ItemInfo i;
        i.ref = { ItemRef::Kind::sample, nextId++ };
        i.name = sv::pathToUtf8 (path.stem());
        i.originalFileName = sv::pathToUtf8 (path.filename());
        i.sourcePath = path;
        i.sourceContentHash = sv::contracts::hashText (contentHashHex (path));
        i.sourcePcmHash = pcmHashOf (path);
        i.sampleRate = rate; i.bitDepth = o.bits; i.isFloat = o.isFloat; i.channels = channels;
        i.frames = (std::int64_t) (data.size() / (std::size_t) channels);
        i.bytes = (std::uint64_t) fs::file_size (path);
        auto ref = cat.add (i);
        tree.addItem (node, ref);
        return ref;
    }
    ExportPlan plan (ExportSettings s = {})
    {
        s.pack.name = "QA Pack";
        auto p = planExport (tree, cat, root, s);
        REQUIRE (p.ok());
        REQUIRE_FALSE (p->hasErrors());
        return *p;
    }
    fs::path write (const ExportPlan& plan)
    {
        auto fsys = makeRealExportFs();
        CopyItemSource src (*fsys);
        ExportRequest r;
        r.destinationParent = out;
        r.guard.libraryRoots = { lib };
        r.jobId = sv::newUuid();
        r.createdAt = "2026-12-02T15:00:00.000Z";
        const auto rep = runExport (plan, r, *fsys, src);
        REQUIRE ((rep.state == JobState::completed || rep.state == JobState::completedWithErrors));
        return rep.target;
    }
};

/** Options that also read every copy's source and compare its content hash. */
QaOptions hashed()
{
    QaOptions o;
    o.verifySourceHashes = true;
    return o;
}

std::vector<float> tone (double hz, double seconds = 0.2, int rate = 44100, int channels = 1) { return svtest::sine (hz, 0.5, seconds, rate, channels); }

} // namespace

TEST_CASE ("pack QA: a clean plan and its written pack give no findings, and nothing is changed", "[export][qa]")
{
    Fixture f;
    const auto drums = f.tree.add ("Drums", f.root);
    const auto bass = f.tree.add ("Bass", f.root);
    svtest::WavOptions b24; b24.bits = 24;
    f.add (drums, "Kick 01.wav", tone (55));
    f.add (drums, "Snare 01.wav", tone (200), 44100, 2, b24);   // one sample rate: mixed rates are a finding (second part)
    f.add (bass, "Reese F#1.wav", tone (46.25, 0.5), 44100, 2, b24);
    ExportSettings s;
    s.rules = NameRules::forFs (TargetFs::fat32);
    const auto plan = f.plan (s);
    const std::vector<QaTarget> targets { qaTargetForFs (TargetFs::fat32), qaTargetForFs (TargetFs::apfs), qaTargetForFs (TargetFs::ext4),
                                          profileTarget ("akai-mpc-standalone") };
    const auto libBefore = snapshot (f.lib);
    auto fsys = makeRealExportFs();
    const auto planReport = checkPlan (plan, targets, *fsys, hashed());
    INFO (describe (planReport));
    CHECK (planReport.findings.empty());
    CHECK (planReport.itemsChecked == 3);
    const auto pack = f.write (plan);
    const auto packBefore = snapshot (pack);
    const auto packReport = checkPack (pack, targets, *fsys);
    INFO (describe (packReport));
    CHECK (packReport.findings.empty());
    CHECK (packReport.itemsChecked == 4);   // three files and the manifest
    CHECK (snapshot (f.lib) == libBefore);
    CHECK (snapshot (pack) == packBefore);
}

TEST_CASE ("pack QA: names that collide on another target", "[export][qa][names]")
{
    Fixture f;
    const auto a = f.tree.add ("Bass", f.root);
    const auto b = f.tree.add ("bass", f.root);
    f.add (a, "one.wav", tone (100));
    f.add (b, "two.wav", tone (110));
    f.add (f.root, "Kick.wav", tone (55));
    f.add (f.root, "sub/KICK.wav", tone (56));   // the catalogue name is the file stem: "KICK"
    f.add (f.root, "nfd/Cafe\xCC\x81.wav", tone (57));
    f.add (f.root, "Caf\xC3\xA9.wav", tone (58));
    ExportSettings s;
    s.rules = NameRules::forFs (TargetFs::ext4);   // case-sensitive: the planner keeps Kick/KICK and Bass/bass apart
    const auto plan = f.plan (s);
    auto fsys = makeRealExportFs();
    const auto r = checkPlan (plan, { qaTargetForFs (TargetFs::ext4), qaTargetForFs (TargetFs::apfs) }, *fsys);
    INFO (describe (r));
    CHECK (findings (r, QaCheck::nameCollision, "ext4").empty());
    const auto onApfs = findings (r, QaCheck::nameCollision, "apfs");
    REQUIRE (onApfs.size() == 2);   // Bass/bass once (not again for files below), Kick/KICK; the planner wrote both Cafés as NFC, so they were already suffixed
    CHECK (onApfs[0]->path == "QA Pack/Bass");
    CHECK (onApfs[0]->related == std::vector<std::string> { "QA Pack/bass" });
    CHECK (onApfs[1]->severity == QaFinding::Severity::error);

    // Writing that plan. Where the local file system tells names apart by case (Linux, as a rule), both
    // names are written, and the written pack shows the same two collisions. Where it does not (Windows;
    // macOS by default), the export's pre-flight finds them (E-114) and refuses it before anything is
    // written: name_collision, with the refused items named.
    // The real file system takes whichever branch it is; the refusal is also checked on every platform
    // through FaultFs's case-insensitive emulation.
    auto exportTo = [&] (ExportFs& efs, const fs::path& dest)
    {
        fs::create_directories (dest);
        CopyItemSource src (efs);
        ExportRequest req;
        req.destinationParent = dest;
        req.guard.libraryRoots = { f.lib };
        req.jobId = sv::newUuid();
        req.createdAt = "2026-12-02T15:00:00.000Z";
        return runExport (plan, req, efs, src);
    };
    auto expectRefused = [&] (const ExportReport& rep, const fs::path& dest)
    {
        INFO (rep.destinationError.code + ": " + rep.destinationError.message);
        INFO (itemErrors (rep));
        CHECK (rep.state == JobState::failed);
        CHECK (rep.destinationError.code == errc::nameCollision);
        std::set<std::string> refused;
        for (const auto& p : plan.items)
            if (rep.items[p.index].code == errc::nameCollision) refused.insert (p.relativePath);
        CHECK (refused == std::set<std::string> { "bass/two.wav", "KICK.wav" });   // inside the second folder; the second Kick
        CHECK (listNames (dest).empty());   // nothing at the target, no staging folder and no probe left
    };
    const auto local = f.out / "local";
    const auto rep = exportTo (*fsys, local);
    if (caseSensitiveAt (f.out))
    {
        INFO (rep.destinationError.code + ": " + rep.destinationError.message);
        INFO (itemErrors (rep));
        REQUIRE (rep.state == JobState::completed);
        const auto before = snapshot (rep.target);
        const auto pr = checkPack (rep.target, { qaTargetForFs (TargetFs::apfs) }, *fsys);
        INFO (describe (pr));
        CHECK (findings (pr, QaCheck::nameCollision).size() == 2);
        CHECK (snapshot (rep.target) == before);
    }
    else expectRefused (rep, local);
    Faults folding;
    folding.caseInsensitive = true;
    FaultFs folded (folding);
    expectRefused (exportTo (folded, f.out / "folded"), f.out / "folded");
}

TEST_CASE ("pack QA: names a target does not allow, or that are too long", "[export][qa][names]")
{
    Fixture f;
    // The names a target refuses are the catalogue's names, so they are plan items only: their source files
    // have names every test platform can hold (Windows cannot create "Kick?.wav", and "CON" is a device).
    const auto question = f.add (f.root, "Kick question.wav", tone (55));
    f.cat.at (question).name = "Kick?";
    const auto device = f.add (f.root, "Console.wav", tone (56));
    f.cat.at (device).name = "CON";
    f.add (f.root, "Caf\xC3\xA9.wav", tone (57));
    f.add (f.root, "A rather long sample name for a device.wav", tone (58));
    ExportSettings s;
    s.rules = NameRules::forFs (TargetFs::ext4);
    const auto plan = f.plan (s);
    auto fsys = makeRealExportFs();
    auto shortPaths = qaTargetForFs (TargetFs::fat32);
    shortPaths.name = "fat32, 40-unit paths";
    shortPaths.rules.maxPathUtf16Units = 40;
    const auto mc = profileTarget ("roland-mc-707-mc-101");   // 16 characters, ASCII (facts to verify)
    const auto r = checkPlan (plan, { qaTargetForFs (TargetFs::ext4), qaTargetForFs (TargetFs::fat32), mc, shortPaths }, *fsys);
    INFO (describe (r));
    CHECK (findings (r, QaCheck::nameInvalid, "ext4").empty());
    const auto fat = findings (r, QaCheck::nameInvalid, "fat32");
    REQUIRE (fat.size() == 2);
    CHECK (fat[0]->path == "QA Pack/CON.wav");
    CHECK (fat[0]->reason.find ("reserved device name") != std::string::npos);
    CHECK (fat[1]->path == "QA Pack/Kick?.wav");
    CHECK (fat[1]->reason.find ("would be written as 'Kick_.wav'") != std::string::npos);
    const auto ascii = findings (r, QaCheck::nameInvalid, mc.name);
    CHECK (std::any_of (ascii.begin(), ascii.end(), [] (const QaFinding* x) { return x->path == "QA Pack/Caf\xC3\xA9.wav" && x->reason.find ("ASCII") != std::string::npos; }));
    const auto tooLong = findings (r, QaCheck::nameTooLong, mc.name);
    REQUIRE (tooLong.size() == 1);
    CHECK (tooLong[0]->path == "QA Pack/A rather long sample name for a device.wav");
    CHECK (tooLong[0]->reason.find ("16 characters before the extension") != std::string::npos);
    const auto longPaths = findings (r, QaCheck::pathTooLong, "fat32, 40-unit paths");
    REQUIRE (longPaths.size() == 1);
    CHECK (longPaths[0]->path == "QA Pack/A rather long sample name for a device.wav");
}

TEST_CASE ("pack QA: missing and changed sources", "[export][qa][sources]")
{
    Fixture f;
    const auto offline = f.add (f.root, "offline.wav", tone (100));
    const auto moved = f.add (f.root, "moved.wav", tone (110));
    const auto grown = f.add (f.root, "grown.wav", tone (120));
    const auto edited = f.add (f.root, "edited.wav", tone (130));
    f.tree.addItem (f.root, ItemRef { ItemRef::Kind::sample, 999 });   // not in the catalogue
    f.add (f.root, "fine.wav", tone (140));
    f.cat.at (offline).online = false;
    fs::rename (f.lib / "moved.wav", f.lib / "moved elsewhere.wav");
    std::ofstream (f.lib / "grown.wav", std::ios::app | std::ios::binary) << "extra";
    {
        auto bytes = readBytes (f.lib / "edited.wav");
        bytes[bytes.size() - 1] ^= 1;   // same size, other content
        std::ofstream (f.lib / "edited.wav", std::ios::binary | std::ios::trunc) << bytes;
    }
    f.sources->accept();   // the person moved and changed these files; from here on the export must not touch them
    ExportSettings s;
    auto p = planExport (f.tree, f.cat, f.root, s);   // has warnings (offline, unavailable), no errors
    REQUIRE (p.ok());
    const auto before = snapshot (f.lib);
    auto fsys = makeRealExportFs();
    const auto quick = checkPlan (*p, {}, *fsys);
    INFO (describe (quick));
    CHECK (findings (quick, QaCheck::missingSource).size() == 3);   // offline, moved, not in the catalogue
    CHECK (findings (quick, QaCheck::sourceChanged).size() == 1);   // grown (size); edited has the same size
    const auto thorough = checkPlan (*p, {}, *fsys, hashed());
    CHECK (findings (thorough, QaCheck::sourceChanged).size() == 2);   // and edited, by its content hash
    for (const auto* x : findings (thorough, QaCheck::missingSource)) CHECK_FALSE (x->reason.empty());
    CHECK (snapshot (f.lib) == before);
    (void) moved; (void) grown; (void) edited;
}

TEST_CASE ("pack QA: formats a target does not take, from the plan and from the files", "[export][qa][formats]")
{
    Fixture f;
    svtest::WavOptions fl; fl.bits = 32; fl.isFloat = true;
    svtest::WavOptions i32; i32.bits = 32;
    f.add (f.root, "air 96k float stereo.wav", tone (440, 0.2, 96000, 2), 96000, 2, fl);
    f.add (f.root, "lofi 22k 32int.wav", tone (330, 0.2, 22050), 22050, 1, i32);
    f.add (f.root, "ok 44k 16 mono.wav", tone (220));
    const auto plan = f.plan();
    const auto polyend = profileTarget ("polyend-tracker");   // 44.1 kHz, 16-bit, mono, WAV: facts to verify
    QaTarget strict { "verified test device", NameRules::forFs (TargetFs::apfs), {} };
    strict.formats.sampleRates = { { 44100 }, true };
    strict.formats.bitDepths = { { 16 }, true };
    strict.formats.channels = { { 1 }, true };
    strict.formats.maxSeconds = 0.1;
    strict.formats.maxSecondsVerified = true;
    auto fsys = makeRealExportFs();
    const auto r = checkPlan (plan, { polyend, strict }, *fsys);
    INFO (describe (r));
    const auto p = findings (r, QaCheck::formatNotAccepted, polyend.name);
    CHECK (p.size() == 5);   // air: rate, float, channels; lofi: rate, 32-bit
    for (const auto* x : p)
    {
        CHECK (x->severity == QaFinding::Severity::warning);   // the profile's facts are still to verify
        CHECK (x->reason.find ("to verify") != std::string::npos);
    }
    const auto s = findings (r, QaCheck::formatNotAccepted, strict.name);
    CHECK (s.size() == 8);   // the same five, and all three are longer than 0.1 s
    for (const auto* x : s) CHECK (x->severity == QaFinding::Severity::error);
    CHECK (std::none_of (p.begin(), p.end(), [] (const QaFinding* x) { return x->path == "QA Pack/ok 44k 16 mono.wav"; }));

    // The written pack: the same findings, read from the files' own headers.
    const auto pack = f.write (plan);
    const auto before = snapshot (pack);
    const auto pr = checkPack (pack, { polyend, strict }, *fsys);
    INFO (describe (pr));
    CHECK (findings (pr, QaCheck::formatNotAccepted, polyend.name).size() == 5);
    CHECK (findings (pr, QaCheck::formatNotAccepted, strict.name).size() == 8);
    CHECK (snapshot (pack) == before);
}

TEST_CASE ("pack QA: the same audio twice in one pack", "[export][qa][duplicates]")
{
    Fixture f;
    const auto data = tone (300);
    f.add (f.root, "a/Hat.wav", data);
    f.add (f.root, "b/Hat copy.wav", data);   // another file, same bytes
    const auto twice = f.add (f.root, "Clap.wav", tone (310));
    const auto other = f.tree.add ("Again", f.root);
    f.tree.addItem (other, twice);             // the same item placed twice
    f.add (f.root, "Unique.wav", tone (320));
    const auto plan = f.plan();
    auto fsys = makeRealExportFs();
    const auto r = checkPlan (plan, {}, *fsys);
    INFO (describe (r));
    const auto d = findings (r, QaCheck::duplicateContent);
    REQUIRE (d.size() == 2);
    for (const auto* x : d)
    {
        CHECK (x->severity == QaFinding::Severity::warning);
        CHECK (x->related.size() == 1);
    }
    const auto pack = f.write (plan);
    const auto pr = checkPack (pack, {}, *fsys);
    INFO (describe (pr));
    CHECK (findings (pr, QaCheck::duplicateContent).size() == 2);
}

TEST_CASE ("pack QA: a written pack checked against its manifest", "[export][qa][pack]")
{
    Fixture f;
    f.add (f.root, "one.wav", tone (100));
    f.add (f.root, "two.wav", tone (110));
    f.add (f.root, "three.wav", tone (120));
    f.add (f.root, "four.wav", tone (130));
    const auto failed = f.add (f.root, "five.wav", tone (140));
    f.cat.at (failed).sourceContentHash = sv::contracts::hashText (std::string (32, '0'));   // the export fails this one
    const auto plan = f.plan();
    const auto pack = f.write (plan);
    // Planted: a removed file, an edited file, a damaged WAV, an added copy, a dot file.
    fs::remove (pack / "one.wav");
    std::ofstream (pack / "two.wav", std::ios::app | std::ios::binary) << "x";
    fs::resize_file (pack / "three.wav", 20);
    fs::copy_file (pack / "four.wav", pack / "four again.wav");
    std::ofstream (pack / ".DS_Store") << "Finder";
    const auto before = snapshot (pack);
    auto fsys = makeRealExportFs();
    const auto r = checkPack (pack, { qaTargetForFs (TargetFs::apfs) }, *fsys);
    INFO (describe (r));
    CHECK (findings (r, QaCheck::missingFile).size() == 1);
    CHECK (findings (r, QaCheck::missingFile)[0]->path == "QA Pack/one.wav");
    CHECK (findings (r, QaCheck::changedFile).size() == 2);      // two.wav, three.wav
    CHECK (findings (r, QaCheck::unreadableFile).size() == 1);   // three.wav's header
    CHECK (findings (r, QaCheck::unlistedFile).size() == 2);     // four again.wav, .DS_Store
    CHECK (findings (r, QaCheck::duplicateContent).size() == 1); // four.wav and four again.wav
    CHECK (findings (r, QaCheck::missingSource).size() == 1);    // five.wav: the export recorded it as failed
    CHECK (findings (r, QaCheck::missingSource)[0]->reason.find ("source_changed") != std::string::npos);
    CHECK (findings (r, QaCheck::nameInvalid).empty());          // a dot file is unlisted, not invalid
    CHECK (snapshot (pack) == before);

    // Without a manifest the file checks are skipped, and the report says so.
    fs::remove (pack / manifestFileName);
    const auto noManifest = checkPack (pack, {}, *fsys);
    REQUIRE (findings (noManifest, QaCheck::missingFile).size() == 1);
    CHECK (findings (noManifest, QaCheck::missingFile)[0]->reason.find ("no manifest") != std::string::npos);
    CHECK (findings (noManifest, QaCheck::unlistedFile).empty());
}

TEST_CASE ("pack QA: profile targets carry their facts' limits and status", "[export][qa]")
{
    const auto mpc = profileTarget ("akai-mpc-standalone");
    CHECK (mpc.name == "akai-mpc-standalone 0.2 (draft)");
    CHECK (mpc.rules.charset == Charset::ascii);
    CHECK (mpc.formats.sampleRates.allowed == std::vector<double> { 44100, 48000, 88200, 96000 });
    CHECK_FALSE (mpc.formats.sampleRates.verified);
    CHECK (mpc.formats.bitDepths.allowed == std::vector<int> { 16, 24 });
    const auto generic = profileTarget ("generic-folder");
    CHECK_FALSE (generic.formats.sampleRates.known());   // no facts, no limits: nothing is checked
}

TEST_CASE ("pack QA: mixed sample rates, loops without a tempo, missing root notes", "[export][qa][metadata]")
{
    Fixture f;
    const auto loops = f.tree.add ("Loops", f.root);
    const auto keys = f.tree.add ("Keys", f.root);
    const auto loop = f.add (loops, "Break 174.wav", tone (110), 48000);
    f.cat.at (loop).type = "loop";
    f.cat.at (loop).tempo = 174.0;
    const auto loopNoTempo = f.add (loops, "Break.wav", tone (120), 44100);
    f.cat.at (loopNoTempo).type = "Loop";
    const auto rooted = f.add (keys, "Rhodes C3.wav", tone (130.81));
    f.cat.at (rooted).rootMidi = 48;
    f.add (keys, "Rhodes.wav", tone (140));
    auto fsys = makeRealExportFs();
    const auto before = snapshot (f.lib);
    const std::vector<QaTarget> none;

    const auto keep = checkPlan (f.plan(), none, *fsys);
    INFO (describe (keep));
    const auto mixed = findings (keep, QaCheck::mixedSampleRates);
    REQUIRE (mixed.size() == 1);
    CHECK (mixed[0]->severity == QaFinding::Severity::warning);
    CHECK (mixed[0]->reason.find ("44100 Hz (3), 48000 Hz (1)") != std::string::npos);
    const auto tempo = findings (keep, QaCheck::missingTempo);
    REQUIRE (tempo.size() == 1);
    CHECK (tempo[0]->path == "QA Pack/Loops/Break.wav");
    CHECK (findings (keep, QaCheck::missingRootNote).empty());   // only when the caller requires root notes
    CHECK (keep.notRun.empty());                                 // no content checks were asked for

    QaOptions roots;
    roots.requireRootNotes = true;
    const auto withRoots = checkPlan (f.plan(), none, *fsys, roots);
    std::set<std::string> rootless;
    for (const auto* x : findings (withRoots, QaCheck::missingRootNote)) rootless.insert (x->path);
    CHECK (rootless == std::set<std::string> { "QA Pack/Keys/Rhodes.wav", "QA Pack/Loops/Break 174.wav", "QA Pack/Loops/Break.wav" });

    ExportSettings one;
    one.audio.mode = AudioTarget::Mode::convert;
    one.audio.sampleRate = 44100;
    CHECK (findings (checkPlan (f.plan (one), none, *fsys), QaCheck::mixedSampleRates).empty());   // a conversion target writes one rate

    // Review 02: mixed rates are an error only where a verified format fact requires one rate per pack.
    // No shipped profile has that fact; these two are the generic profile with it added.
    auto uniform = [] (const char* status)
    {
        auto text = readBytes (svtest::sourceDir() / "schema/export-profiles/generic-folder.json");
        const std::string facts = "\"facts\": {}";
        const auto at = text.find (facts);
        REQUIRE (at != std::string::npos);
        text.replace (at, facts.size(), std::string ("\"facts\": { \"audio.uniform_sample_rate\": { \"value\": true, \"status\": \"") + status + "\" } }");
        auto t = qaTargetFromProfile (text);
        REQUIRE (t.ok());
        return *t;
    };
    const auto verifiedUniform = uniform ("verified");
    const auto toVerifyUniform = uniform ("to-verify");
    CHECK (verifiedUniform.formats.uniformSampleRate);
    CHECK (verifiedUniform.formats.uniformSampleRateVerified);
    CHECK_FALSE (toVerifyUniform.formats.uniformSampleRateVerified);
    const auto byTarget = checkPlan (f.plan(), { verifiedUniform, qaTargetForFs (TargetFs::fat32) }, *fsys);
    const auto strictMixed = findings (byTarget, QaCheck::mixedSampleRates);
    REQUIRE (strictMixed.size() == 1);   // for the target that needs one rate; no generic warning besides
    CHECK (strictMixed[0]->severity == QaFinding::Severity::error);
    CHECK (strictMixed[0]->target == verifiedUniform.name);
    const auto unverifiedReport = checkPlan (f.plan(), { toVerifyUniform }, *fsys);   // kept: findings() points into it
    const auto unverified = findings (unverifiedReport, QaCheck::mixedSampleRates);
    REQUIRE (unverified.size() == 1);
    CHECK (unverified[0]->severity == QaFinding::Severity::warning);
    CHECK (unverified[0]->reason.find ("a fact still to verify") != std::string::npos);
    CHECK (findings (checkPlan (f.plan (one), { verifiedUniform }, *fsys), QaCheck::mixedSampleRates).empty());
    CHECK (snapshot (f.lib) == before);
}

TEST_CASE ("pack QA: content checks from Phase 1 measurements, with the caller's limits", "[export][qa][content]")
{
    Fixture f;
    const auto drums = f.tree.add ("Drums", f.root);
    auto measured = [&] (const char* file, SourceMeasurements m)
    {
        const auto ref = f.add (drums, file, tone (100));
        f.cat.at (ref).measured = m;
        return ref;
    };
    SourceMeasurements clean;
    clean.truePeakDbtp = -1.5; clean.loudnessMaxMomentary = -12.0; clean.dcOffset = 0.0001; clean.clippedSamples = 0; clean.leadSilenceMs = 2.0;
    measured ("Clean.wav", clean);
    auto clipped = clean; clipped.clippedSamples = 3;
    measured ("Clipped.wav", clipped);
    auto hot = clean; hot.truePeakDbtp = 0.4;
    measured ("Hot.wav", hot);
    auto dc = clean; dc.dcOffset = -0.02;
    measured ("Offset.wav", dc);
    auto late = clean; late.leadSilenceMs = 120.0;
    measured ("Late.wav", late);
    auto quiet = clean; quiet.loudnessMaxMomentary = -30.0;
    measured ("Quiet.wav", quiet);
    auto partial = clean; partial.dcOffset.reset();
    measured ("Partial.wav", partial);
    f.add (drums, "Unanalysed.wav", tone (300));                                   // no measurements at all
    const auto src = f.cat.at ({ ItemRef::Kind::sample, 1 });
    // A render. makeVirtual copies its source's catalogue row, measurements included; they describe the
    // source, not the render, so it is still not measured.
    f.tree.addItem (drums, f.cat.add (makeVirtual (50, "Clean variation", src)));
    auto fsys = makeRealExportFs();
    const auto before = snapshot (f.lib);
    const std::vector<QaTarget> none;
    const auto plan = f.plan();

    SECTION ("off unless asked: no content findings and nothing listed as not run")
    {
        const auto r = checkPlan (plan, none, *fsys);
        INFO (describe (r));
        for (auto c : { QaCheck::notMeasured, QaCheck::clipping, QaCheck::truePeakOver, QaCheck::dcOffset, QaCheck::leadingSilence, QaCheck::loudnessSpread })
            CHECK (findings (r, c).empty());
        CHECK (r.notRun.empty());
    }
    SECTION ("every planted problem is found, with its value and the limit")
    {
        QaOptions o;
        o.contentChecks = true;
        o.truePeakMaxDbtp = -1.0;
        o.dcOffsetMax = 0.01;
        o.leadSilenceMaxMs = 50.0;
        o.loudnessSpreadMaxLu = 12.0;
        const auto r = checkPlan (plan, none, *fsys, o);
        INFO (describe (r));
        auto paths = [&] (QaCheck c)
        {
            std::set<std::string> out;
            for (const auto* x : findings (r, c)) out.insert (x->path);
            return out;
        };
        CHECK (paths (QaCheck::clipping) == std::set<std::string> { "QA Pack/Drums/Clipped.wav" });
        CHECK (paths (QaCheck::truePeakOver) == std::set<std::string> { "QA Pack/Drums/Hot.wav" });
        CHECK (paths (QaCheck::dcOffset) == std::set<std::string> { "QA Pack/Drums/Offset.wav" });
        CHECK (paths (QaCheck::leadingSilence) == std::set<std::string> { "QA Pack/Drums/Late.wav" });
        const auto spread = findings (r, QaCheck::loudnessSpread);
        REQUIRE (spread.size() == 1);
        CHECK (spread[0]->related == std::vector<std::string> { "QA Pack/Drums/Quiet.wav" });
        CHECK (spread[0]->reason.find ("differ by 18.0 LU, more than the limit of 12.0 LU") != std::string::npos);
        CHECK (findings (r, QaCheck::truePeakOver)[0]->reason.find ("0.40 dBTP is above the limit of -1.00 dBTP") != std::string::npos);
        // Missing data is an error, never a pass: the unanalysed file, the missing DC value and the render.
        CHECK (paths (QaCheck::notMeasured) == std::set<std::string> { "QA Pack/Drums/Unanalysed.wav", "QA Pack/Drums/Partial.wav",
                                                                       "QA Pack/Drums/Clean variation.wav" });
        for (const auto* x : findings (r, QaCheck::notMeasured)) CHECK (x->severity == QaFinding::Severity::error);
        for (const auto& x : r.findings)
            if (x.check != QaCheck::notMeasured) CHECK (x.severity == QaFinding::Severity::warning);
        CHECK (r.notRun.empty());
        CHECK (r.hasErrors());
    }
    SECTION ("a limit that is not set: that check does not run, and the report says so")
    {
        QaOptions o;
        o.contentChecks = true;
        const auto r = checkPlan (plan, none, *fsys, o);
        INFO (describe (r));
        CHECK (findings (r, QaCheck::clipping).size() == 1);   // clipping needs no limit
        for (auto c : { QaCheck::truePeakOver, QaCheck::dcOffset, QaCheck::leadingSilence, QaCheck::loudnessSpread })
            CHECK (findings (r, c).empty());
        CHECK (r.notRun.size() == 4);
        // Partial.wav lacks only dc_offset, which no check asked for now.
        std::set<std::string> unmeasured;
        for (const auto* x : findings (r, QaCheck::notMeasured)) unmeasured.insert (x->path);
        CHECK (unmeasured == std::set<std::string> { "QA Pack/Drums/Unanalysed.wav", "QA Pack/Drums/Clean variation.wav" });
    }
    CHECK (snapshot (f.lib) == before);
}
