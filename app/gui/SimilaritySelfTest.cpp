#include "SimilaritySelfTest.h"
#include "AppModel.h"
#include "Inspector.h"
#include "DuplicateReviewWindow.h"
#include "Settings.h"
#include "SimilarPanel.h"
#include "Theme.h"
#include "sv/core/Hash.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/similarity/Classification.h"
#include "sv/similarity/Fingerprint.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <set>

namespace sv::gui {

namespace fs = std::filesystem;
namespace svc = similarity::service;
using similarity::Classification;

namespace {

juce::String argumentAfter (const juce::StringArray& args, const juce::String& name)
{
    const int i = args.indexOf (name);
    return i >= 0 && i + 1 < args.size() ? args[i + 1] : juce::String();
}

constexpr int rate = 44100;

std::vector<float> reese()
{
    const auto n = (std::size_t) (1.6 * rate);
    std::vector<float> v (n, 0.0f);
    const double hz[] = { 55.0, 55.37, 110.2 };
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / rate;
        double s = 0.0;
        for (int k = 0; k < 3; ++k) s += 0.3 * (2.0 * std::fmod (0.13 * k + hz[k] * (double) i / rate, 1.0) - 1.0);
        v[i] = (float) (s * std::min (1.0, t / 0.01) * std::exp (-t / 1.2));
    }
    return v;
}

/** The same patch at another note, rendered separately with the same length (D-45: "Same sound, other note"). */
std::vector<float> reeseAt (double semitones)
{
    const double k = std::pow (2.0, semitones / 12.0);
    const auto n = (std::size_t) (1.6 * rate);
    std::vector<float> v (n, 0.0f);
    const double hz[] = { 55.0 * k, 55.37 * k, 110.2 * k };
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / rate;
        double s = 0.0;
        for (int j = 0; j < 3; ++j) s += 0.3 * (2.0 * std::fmod (0.13 * j + hz[j] * (double) i / rate, 1.0) - 1.0);
        v[i] = (float) (s * std::min (1.0, t / 0.01) * std::exp (-t / 1.2));
    }
    return v;
}

/** A sampler-style repitch (D-44: "Repitched copy"): played faster, so higher and shorter. */
std::vector<float> repitched (const std::vector<float>& x, double semitones)
{
    const auto down = (std::int64_t) std::llround (1000.0 * std::pow (2.0, semitones / 12.0));
    const auto y = similarity::resamplePoly (std::vector<double> (x.begin(), x.end()), 1000, down);
    return std::vector<float> (y.begin(), y.end());
}

std::vector<float> chord()
{
    const auto n = (std::size_t) (1.2 * rate);
    std::vector<float> v (n, 0.0f);
    const double hz[] = { 261.63, 329.63, 392.0 };
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / rate;
        double s = 0.0;
        for (int k = 0; k < 3; ++k) s += 0.2 * (2.0 * std::fmod (0.13 * k + hz[k] * (double) i / rate, 1.0) - 1.0);
        v[i] = (float) (s * std::min (1.0, t / 0.005) * std::exp (-t / 0.5));
    }
    return v;
}

std::vector<float> scaled (std::vector<float> x, double g) { for (auto& v : x) v = (float) ((double) v * g); return x; }

std::vector<float> to48k (const std::vector<float>& x)
{
    const auto y = similarity::resamplePoly (std::vector<double> (x.begin(), x.end()), 160, 147);
    return std::vector<float> (y.begin(), y.end());
}

bool writeWav (const fs::path& file, const std::vector<float>& mono, int sampleRate, const juce::String& description = {})
{
    fs::create_directories (file.parent_path());
    std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::FileOutputStream> (juce::File (juce::String (file.string())));
    auto options = juce::AudioFormatWriterOptions().withSampleRate (sampleRate).withNumChannels (1).withBitsPerSample (16);
    if (description.isNotEmpty()) options = options.withMetadata (juce::WavAudioFormat::bwavDescription, description);
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (out, options);
    if (! w) return false;
    const float* ch[1] = { mono.data() };
    return w->writeFromFloatArrays (ch, 1, (int) mono.size());
}

sv::Hash128 fileHash (const fs::path& p)
{
    juce::MemoryBlock b;
    juce::File (juce::String (p.string())).loadFileAsData (b);
    return sv::xxh3_128 (b.getData(), b.getSize());
}

} // namespace

struct SimilaritySelfTest::Impl final : private juce::Timer
{
    Impl (const juce::StringArray& args, MakeMainWindow make, std::function<void (int)> onDone) : done (std::move (onDone)), makeMainWindow (std::move (make))
    {
        out = fs::absolute (fs::path (argumentAfter (args, "--similarity-selftest").toStdString()));
        fs::create_directories (out);
        lib = out / "similarity-library";
        std::error_code ec;
        if (fs::exists (lib)) { fail ("OUTDIR/similarity-library exists already: use a new OUTDIR (nothing is overwritten)"); return; }
        // the generated library, written before it is registered
        const auto r = reese();
        bool ok = writeWav (lib / "Bass" / "SimTest_Reese.wav", r, rate);
        fs::copy_file (lib / "Bass" / "SimTest_Reese.wav", lib / "Bass" / "SimTest_Reese_copy.wav", ec);
        ok = ok && ! ec && writeWav (lib / "Bass" / "SimTest_Reese_tagged.wav", r, rate, "the same audio with a description chunk");
        ok = ok && writeWav (lib / "Bass" / "SimTest_Reese_minus6dB.wav", scaled (r, 0.5), rate);
        ok = ok && writeWav (lib / "Bass" / "SimTest_Reese_48k.wav", to48k (r), 48000);
        ok = ok && writeWav (lib / "Keys" / "SimTest_Chord.wav", chord(), rate);
        ok = ok && writeWav (lib / "Bass" / "SimTest_Reese_up2.wav", repitched (r, 2.0), rate);       // Repitched copy
        ok = ok && writeWav (lib / "Bass" / "SimTest_Reese_note3.wav", reeseAt (3.0), rate);          // Same sound, other note
        if (! ok) { fail ("could not write the generated library"); return; }
        for (const auto& e : fs::recursive_directory_iterator (lib))
            if (e.is_regular_file()) before[e.path().string()] = fileHash (e.path());

        AppModel::Options o;
        o.database = argumentAfter (args, "--db").toStdString();
        o.peaks = argumentAfter (args, "--peaks").toStdString();
        o.audio = false;
        o.simulatedAudio = true;
        o.watchFolders = false;
        o.autoUpdate = false;
        model = std::make_unique<AppModel> (o);
        check (model->similarity() != nullptr, "the app's model started the similarity service");
        if (! model->similarity()) { finish(); return; }
        try { libraryId = model->addLibrary (lib); }
        catch (const std::exception& e) { fail (std::string ("could not add the generated library: ") + e.what()); return; }
        check (libraryId > 0, "the generated library was added (a scan started)");
        inspector = std::make_unique<Inspector> (*model);
        inspector->setSize (theme().px (S::inspectorWidth), 1180);
        window = std::make_unique<juce::DocumentWindow> ("SONIC-VAULT similarity self-test", theme().colour (C::base), 0);
        window->setUsingNativeTitleBar (true);
        window->setContentNonOwned (inspector.get(), true);
        window->setVisible (true);
        startTimer (100);
    }
    ~Impl() override { stopTimer(); app = {}; reviewWindow.reset(); window.reset(); inspector.reset(); model.reset(); }

    void check (bool ok, const std::string& what)
    {
        std::fprintf (stdout, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
        std::fflush (stdout);
        if (! ok) ++failures;
    }
    void fail (const std::string& why)
    {
        std::fprintf (stderr, "similarity self-test failed: %s\n", why.c_str());
        ++failures;
        juce::MessageManager::callAsync ([this] { done (1); });
    }
    void snap (const std::string& name)
    {
        const auto img = inspector->createComponentSnapshot (inspector->getLocalBounds(), true, 1.0f);
        juce::File file (juce::String ((out / name).string()));
        file.deleteFile();
        juce::FileOutputStream f (file);
        if (f.openedOk()) juce::PNGImageFormat().writeImageToStream (img, f);
    }
    void snapWindow (const std::string& name)
    {
        auto* c = reviewWindow->getContentComponent();
        const auto img = c->createComponentSnapshot (c->getLocalBounds(), true, 1.0f);
        juce::File file (juce::String ((out / name).string()));
        file.deleteFile();
        juce::FileOutputStream f (file);
        if (f.openedOk()) juce::PNGImageFormat().writeImageToStream (img, f);
    }
    std::int64_t idOf (const std::string& filename)
    {
        auto q = model->database().prepare ("SELECT id FROM sample_files WHERE filename = ? AND library_id = ?");
        q.bind (1, filename).bind (2, libraryId);
        return q.step() ? q.int64 (0) : 0;
    }
    // ---- SV-ENG-004 ----
    std::int64_t idIn (std::int64_t library, const std::string& filename)
    {
        auto q = model->database().prepare ("SELECT id FROM sample_files WHERE filename = ? AND library_id = ?");
        q.bind (1, filename).bind (2, library);
        return q.step() ? q.int64 (0) : 0;
    }
    void setSecondState (const char* state) { model->database().prepare ("UPDATE libraries SET state = ? WHERE id = ?").bind (1, state).bind (2, secondId).exec(); }
    /** The person browses something else, with words typed. */
    void away()
    {
        Source s;
        s.kind = SourceKind::folder;
        s.libraryId = libraryId;
        s.label = "similarity-library";
        model->setSource (s);
        model->setQueryText ("SimTest_Chord");
        (void) app.notices();
    }
    /** Library > Review Duplicates at the sample's group, then the button on that file. */
    void pressInReview (const char* button, std::int64_t id)
    {
        auto* review = app.review (id);
        review->refreshNow (id);
        review->press (button, id);
    }
    void checkShown (std::int64_t id, std::int64_t library, const std::string& what)
    {
        const auto said = app.notices();
        const auto& src = model->source();
        const bool place = library == 0 ? src.kind == SourceKind::all : src.kind == SourceKind::folder && src.libraryId == library && src.relPath.empty();
        check (model->selectedId() == id && place && model->queryText().isEmpty() && said.isEmpty(),
               what + ": selected in " + (library == 0 ? "All Samples" : "its own library") + saidText (said));
        closeAlerts();
    }
    static std::string saidText (const juce::StringArray& said) { return said.isEmpty() ? std::string() : " [said: " + said.joinIntoString (" | ").toStdString() + "]"; }
    static void closeAlerts() { juce::ModalComponentManager::getInstance()->cancelAllModalComponents(); }
    static bool listed (const DuplicateReviewWindow& review, std::int64_t id)
    {
        for (const auto& g : review.review().groups) for (const auto& c : g.copies) if (c.sampleId == id) return true;
        return false;
    }
    juce::StringArray lateNotices;
    int opening = 0;                                       // case 33's way in
    std::int64_t thirdId = 0;
    std::optional<std::int64_t> selectedThen;
    Source sourceThen;
    std::size_t editorsOpen = 0;
    int waitFrom = 0;

    SimilarPanel& panel() { return inspector->similarPanel(); }
    bool panelReady() { return panel().queriesMade() > seenQueries && ! panel().waitingForResults(); }
    const svc::DuplicateEntry* entry (std::int64_t id)
    {
        if (! panel().duplicates()) return nullptr;
        for (const auto& e : panel().duplicates()->entries)
            if (e.sampleId == id) return &e;
        return nullptr;
    }

    void timerCallback() override
    {
        model->poll();
        if (++ticks > 3000) { check (false, "finished within 300 s (step " + std::to_string (step) + ")"); finish(); return; }
        auto* service = model->similarity();
        switch (step)
        {
            case 0:   // the scan
                if (model->scanRunning()) return;
                check (model->database().scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed' AND library_id = " + std::to_string (libraryId)) == 8,
                       "the scan analysed the eight generated files");
                service->requestUpdate (true);
                step = 1;
                return;
            case 1:   // indexing on the service's thread
            {
                if (! service->waitIdle (std::chrono::milliseconds (0))) return;
                const auto st = service->status();
                check (st.lastError.empty() && st.done >= 5, "the similarity service indexed the library on its own thread (" + std::to_string (st.done)
                       + " decoded audio computed, " + std::to_string (st.indexed) + " searchable, " + std::to_string (st.comparisons) + " fingerprint comparisons, "
                       + std::to_string (st.nearGroups) + " near-duplicate groups, " + juce::String (st.secondsWorking, 2).toStdString() + " s of work)");
                check (model->database().scalarInt ("SELECT count(*) FROM feature_vectors f JOIN sample_files s ON s.audio_hash = f.audio_hash WHERE s.library_id = "
                                                    + std::to_string (libraryId) + " AND f.decoder <> '' AND f.segment = -1") >= 2 * 6,
                       "feature vectors are stored per decoded audio with their decoder (migration 0011, feature_vectors)");
                check (model->database().scalarInt ("SELECT count(*) FROM embeddings") == 0, "no embeddings are stored (no verified model exists, D-13)");
                reeseId = idOf ("SimTest_Reese.wav");
                copy = idOf ("SimTest_Reese_copy.wav");
                tagged = idOf ("SimTest_Reese_tagged.wav");
                gain = idOf ("SimTest_Reese_minus6dB.wav");
                r48 = idOf ("SimTest_Reese_48k.wav");
                up2 = idOf ("SimTest_Reese_up2.wav");
                note3 = idOf ("SimTest_Reese_note3.wav");
                model->refresh (true);
                check (model->selectBySubstring ("SimTest_Reese.wav") && model->selectedId() == reeseId, "selected the generated Reese bass");
                seenQueries = panel().queriesMade();
                inspector->setTab (2);
                step = 20;
                return;
            }
            case 20:   // as the app starts for someone who never touched the switch (D-58, owner item 3 = b)
            {
                if (! panelReady()) return;
                check (! svc::experimentalNearDuplicatesDefault && ! service->experimentalNearDuplicates() && ! model->experimentalNearDuplicatesChosen(),
                       "the experimental suggestions are off by default");
                const auto& d = panel().duplicates();
                const auto* c1 = entry (copy);
                const auto* c2 = entry (tagged);
                check (d && d->entries.size() == 2 && c1 && c1->kind == Classification::identicalFile && c2 && c2->kind == Classification::sameAudio,
                       "by default the tab lists the identical file and the same audio, and no near duplicate");
                check (panel().pitchQueriesMade() == 0 && ! panel().waitingForPitch() && ! panel().pitchRelations(),
                       "by default repitched copies and other notes are neither looked for nor shown");
                bool labelled = false;
                if (panel().similar()) for (const auto& m : panel().similar()->matches) labelled = labelled || m.duplicate.has_value();
                check (panel().similar() && ! panel().similar()->matches.empty() && ! labelled, "by default closest matches are listed without a duplicate label");
                const auto answer = panel().duplicateAnswer();
                check (answer.any && answer.headline == "1 identical file, 1 more with the same audio", "SV-BETA-010: the tab says at once: \"" + answer.headline + "\"");
                snap ("similar-tab-default.png");
                {
                    // a choice made in an earlier version wins over the new default, either way
                    const juce::File file (juce::String ((out / "settings-choice.xml").string()));
                    for (const bool chosen : { true, false })
                    {
                        { Settings s { fs::path (file.getFullPathName().toStdString()) }; s.setExperimentalNearDuplicates (chosen); s.save(); }
                        Settings again { fs::path (file.getFullPathName().toStdString()) };
                        check (again.experimentalNearDuplicates (svc::experimentalNearDuplicatesDefault) == chosen,
                               std::string ("a saved choice (") + (chosen ? "on" : "off") + ") is kept");
                    }
                }
                // everything below tests what the switch turns on
                seenQueries = panel().queriesMade();
                panel().setNearDuplicateSuggestions (true);
                step = 2;
                return;
            }
            case 2:   // the Similar tab, spectral, and the pitch relationships (a second, slower query)
            {
                if (! panelReady() || panel().waitingForPitch() || panel().pitchQueriesMade() == 0) return;
                {
                    const auto& p = panel().pitchRelations();
                    const svc::PitchEntry* a = nullptr;
                    const svc::PitchEntry* b = nullptr;
                    bool onlyThose = p.has_value();
                    if (p)
                        for (const auto& e : p->entries)
                        {
                            if (e.sampleId == up2) a = &e;
                            else if (e.sampleId == note3) b = &e;
                            else onlyThose = false;
                        }
                    check (p && p->state == svc::PitchResult::State::ok && p->verified == p->candidates,
                           "the pitch relationships were checked on a worker: " + (p ? std::to_string (p->verified) + " candidates decoded and verified in "
                           + juce::String (p->milliseconds, 0).toStdString() + " ms" : std::string ("no result")));
                    check (a && a->kind == Classification::repitchedCopy && std::string (similarity::classificationLabel (a->kind)) == "Repitched copy"
                               && a->mode == "varispeed" && std::abs (a->semitones - 2.0) < 0.1,
                           "D-44: the copy played 2 semitones faster is a \"Repitched copy\" (pitch-variant/0.2-proto, score "
                               + (a ? juce::String (a->score, 3).toStdString() : std::string ("-")) + ")");
                    check (b && b->kind == Classification::sameSoundOtherNote && std::string (similarity::classificationLabel (b->kind)) == "Same sound, other note"
                               && std::abs (b->semitones - 3.0) < 0.1 && ! b->noteOther,
                           "D-45: the patch played 3 semitones higher at the same length is \"Same sound, other note\", with no note shown (no root note of yours)");
                    check (onlyThose, "no other sound is named a pitch relationship of the Reese (the near duplicates stay near duplicates, D-44)");
                    snap ("similar-tab-pitch.png");
                    panel().setShowOtherNotes (false);
                    check (! panel().showingOtherNotes(), "D-45's own filter hides \"Same sound, other note\"");
                    snap ("similar-tab-pitch-filtered.png");
                    panel().setShowOtherNotes (true);
                }
                check (panel().isVisible(), "the Similar tab shows its panel");
                const auto* e1 = entry (copy);
                const auto* e2 = entry (tagged);
                const auto* e3 = entry (gain);
                const auto* e4 = entry (r48);
                check (e1 && e1->kind == Classification::identicalFile && std::string (similarity::classificationLabel (e1->kind)) == "Identical file",
                       "Duplicates: the byte-identical copy is an \"Identical file\"");
                check (e2 && e2->kind == Classification::sameAudio && std::string (similarity::classificationLabel (e2->kind)) == "Same audio",
                       "Duplicates: the copy with a description chunk is \"Same audio\"");
                check (e3 && e3->kind == Classification::nearDuplicate && e3->score && e3->relation == "gain"
                           && e4 && e4->kind == Classification::nearDuplicate && e4->relation == "resample",
                       "Duplicates: the -6 dB copy and the 48 kHz conversion are \"Near duplicate\"s (fingerprint scores "
                       + (e3 && e3->score ? juce::String (*e3->score, 4).toStdString() : std::string ("-")) + " and "
                       + (e4 && e4->score ? juce::String (*e4->score, 4).toStdString() : std::string ("-")) + ")");
                const auto& s = panel().similar();
                check (s && s->state == svc::SimilarResult::State::ok && s->matches.size() >= 3
                           && ((s->matches[0].sampleId == gain && s->matches[1].sampleId == r48) || (s->matches[0].sampleId == r48 && s->matches[1].sampleId == gain))
                           && s->matches[0].duplicate == Classification::nearDuplicate,
                       "Closest matches (spectral): the two near duplicates first, labelled \"Near duplicate\"");
                bool noOwnAudio = s.has_value();
                if (s) for (const auto& m : s->matches) noOwnAudio = noOwnAudio && m.sampleId != reeseId && m.sampleId != copy && m.sampleId != tagged;
                check (noOwnAudio, "Closest matches never list the sample's own decoded audio (its copies)");
                std::printf ("status line: %s\n", panel().statusLine().c_str());
                snap ("similar-tab.png");
                seenQueries = panel().queriesMade();
                panel().setMode (svc::CompareBy::pitchIndependent);
                step = 3;
                return;
            }
            case 3:   // pitch-independent
            {
                if (! panelReady()) return;
                const auto& s = panel().similar();
                check (s && s->mode == svc::CompareBy::pitchIndependent && s->state == svc::SimilarResult::State::ok && ! s->matches.empty(),
                       "Compare by \"Pitch-independent\" gives its own ranked list");
                snap ("similar-tab-pitch-independent.png");
                panel().setMode (svc::CompareBy::spectral);
                seenQueries = panel().queriesMade();
                const auto why = panel().pressDecision (gain, 0);
                check (! why, "\"Not a duplicate\" on the -6 dB copy was saved" + (why ? ": " + *why : std::string()));
                check (model->database().scalarInt ("SELECT count(*) FROM near_duplicate_decisions WHERE ended_at IS NULL AND decision = 'not_duplicate'") == 1,
                       "the decision is stored in near_duplicate_decisions (keyed by the two decoded-audio hashes)");
                step = 4;
                return;
            }
            case 4:
            {
                if (! panelReady() || ! service->waitIdle (std::chrono::milliseconds (0))) return;
                const auto* e = entry (gain);
                check (e && e->yours == similarity::PairDecision::notDuplicate, "the Similar tab shows your decision (\"You said: not a duplicate\", Undo)");
                const auto& s = panel().similar();
                bool unflagged = s.has_value();
                if (s) for (const auto& m : s->matches) if (m.sampleId == gain) unflagged = ! m.duplicate.has_value();
                check (unflagged, "after your decision the -6 dB copy is no longer labelled a near duplicate among the matches");
                snap ("similar-tab-decision.png");
                seenQueries = panel().queriesMade();
                const auto why = panel().pressDecision (gain, 2);
                check (! why && model->database().scalarInt ("SELECT count(*) FROM near_duplicate_decisions WHERE end_reason = 'withdrawn'") == 1
                           && model->database().scalarInt ("SELECT count(*) FROM near_duplicate_decisions") == 1,
                       "Undo withdrew it: the row is ended ('withdrawn'), never deleted");
                step = 5;
                return;
            }
            case 5:
            {
                if (! panelReady()) return;
                const auto* e = entry (gain);
                check (e && ! e->yours, "after Undo the pair is a suggestion again");
                bool same = true;
                for (const auto& [path, h] : before)
                    same = same && fs::exists (path) && fileHash (path) == h;
                check (same && before.size() == 8, "no library file was changed (xxh3-128 of all eight before and after)");
                // the experimental near-duplicate suggestions switch (D-52): off, then on again
                matchesBefore.clear();
                if (panel().similar()) for (const auto& m : panel().similar()->matches) matchesBefore.push_back (m.sampleId);
                seenQueries = panel().queriesMade();
                panel().setNearDuplicateSuggestions (false);
                step = 7;
                return;
            }
            case 7:
            {
                if (! panelReady()) return;
                const auto& d = panel().duplicates();
                bool anyNear = false;
                if (d) for (const auto& e : d->entries) anyNear = anyNear || e.kind == Classification::nearDuplicate;
                const auto* c1 = entry (copy);
                const auto* c2 = entry (tagged);
                check (d && d->nearSwitchedOff && ! anyNear, "switch off: no \"Near duplicate\" is listed");
                check (c1 && c1->kind == Classification::identicalFile && c2 && c2->kind == Classification::sameAudio,
                       "switch off: \"Identical file\" and \"Same audio\" are still listed");
                std::vector<std::int64_t> now;
                bool labelled = false;
                if (panel().similar())
                    for (const auto& m : panel().similar()->matches) { now.push_back (m.sampleId); labelled = labelled || m.duplicate.has_value(); }
                check (now == matchesBefore && ! now.empty() && ! labelled, "switch off: the closest matches are the same sounds in the same order, none labelled a near duplicate");
                check (! panel().pitchRelations() && ! panel().waitingForPitch(), "switch off: repitched copies and other notes are hidden with them (one switch)");
                check (model->experimentalNearDuplicatesChosen(), "the choice is remembered for saving");
                snap ("similar-tab-near-off.png");
                seenQueries = panel().queriesMade();
                panel().setNearDuplicateSuggestions (true);
                step = 8;
                return;
            }
            case 8:
            {
                if (! panelReady()) return;
                const auto* e3 = entry (gain);
                check (e3 && e3->kind == Classification::nearDuplicate, "switch on again: the near duplicates are listed again");
                step = 9;
                return;
            }
            case 9:    // SV-BETA-010: the library-wide review of the exact classes
            {
                reviewWindow = std::make_unique<DuplicateReviewWindow> (*model);
                reviewWindow->onShowInBrowser = [this] (std::int64_t id) { shownId = id; };
                reviewWindow->onOpenInEditor = [this] (std::int64_t id) { openedId = id; };
                reviewWindow->setVisible (true);
                reviewWindow->refresh (reeseId);
                step = 10;
                return;
            }
            case 10:
            {
                if (reviewWindow->loading() || reviewWindow->loadsMade() == 0) return;
                const auto* g = reviewWindow->chosenGroup();
                std::set<std::int64_t> ids;
                if (g) for (const auto& c : g->copies) ids.insert (c.sampleId);
                check (g && g->kind == Classification::identicalFile && ids == std::set<std::int64_t> { reeseId, copy },
                       "Review Duplicates opens at the selected sample's identical files: it and its copy");
                bool onlyExact = true, audioGroup = false, nearListed = false;
                for (const auto& x : reviewWindow->review().groups)
                {
                    onlyExact = onlyExact && (x.kind == Classification::identicalFile || x.kind == Classification::sameAudio);
                    std::set<std::int64_t> members;
                    for (const auto& c : x.copies) { members.insert (c.sampleId); nearListed = nearListed || c.sampleId == gain || c.sampleId == r48 || c.sampleId == up2 || c.sampleId == note3; }
                    audioGroup = audioGroup || (x.kind == Classification::sameAudio && members == std::set<std::int64_t> { reeseId, copy, tagged });
                }
                check (audioGroup, "the tagged copy is in a separate \"Same audio\" group");
                check (onlyExact && ! nearListed, "near duplicates, repitched copies and other notes are never listed there, with the switch on");
                const auto buttons = reviewWindow->buttonsShown();
                check (buttons == juce::StringArray ({ "Keep this one", "Listen", "Show in Browser", "Open in Editor", "Reveal in Finder" }),
                       "each file offers: " + buttons.joinIntoString (", ").toStdString() + "; nothing that deletes, moves or replaces a file");
                reviewWindow->press ("Show in Browser", copy);
                reviewWindow->press ("Open in Editor", copy);
                check (shownId == copy && openedId == copy, "Show in Browser and Open in Editor name the file they were pressed on");
                check (! reviewWindow->keep (copy, true), "\"Keep this one\" was saved");
                reviewWindow->refreshNow();
                g = reviewWindow->chosenGroup();
                bool noted = false;
                if (g) for (const auto& c : g->copies) noted = noted || (c.sampleId == copy && c.chosen);
                check (noted, "the note is there after reading the library again, on the same group");
                snapWindow ("duplicate-review.png");
                bool same = true;
                for (const auto& [path, h] : before) same = same && fs::exists (path) && fileHash (path) == h;
                check (same && model->database().scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed' AND library_id = " + std::to_string (libraryId)) == 8,
                       "the review changed no file and no sample");
                check (model->selectSample (reeseId) && model->selectedId() == reeseId, "a sample can be shown in the browser by its identity");
                reviewWindow.reset();
                // For the owner's questions (limitation L1, not a check): two generated synth basses of the showcase
                // on the same note, which the fingerprint may suggest as near duplicates.
                if (model->selectBySubstring ("Reese_Wide_Detuned_G1"))
                {
                    seenQueries = panel().queriesMade();
                    inspector->updateFromModel();
                    step = 6;
                    return;
                }
                step = 30;
                return;
            }
            case 6:
            {
                if (! panelReady()) return;
                if (panel().duplicates())
                    for (const auto& e : panel().duplicates()->entries)
                        std::printf ("same-note example (L1, generated showcase sounds): %s, %s, score %.4f\n", similarity::classificationLabel (e.kind),
                                     e.filename.c_str(), e.score.value_or (-1.0));
                snap ("similar-tab-same-note.png");
                step = 30;
                return;
            }
            // ---- SV-ENG-004: Show in Browser and Open in Editor through the application's main window ----------------
            case 30:
            {
                second = out / "second-library";
                std::error_code ec, ec2;
                const bool ok = writeWav (second / "Music" / "SimTest_Track.wav", reeseAt (7.0), rate);
                fs::copy_file (second / "Music" / "SimTest_Track.wav", second / "SimTest_Track copy.wav", ec);
                fs::copy_file (lib / "Keys" / "SimTest_Chord.wav", second / "SimTest_Chord away.wav", ec2);
                check (ok && ! ec && ! ec2, "a second generated library was written: two copies of a track, and a copy of the first library's chord");
                secondId = model->addLibrary (second);
                step = 31;
                return;
            }
            case 31:
            {
                if (model->scanRunning()) return;
                track = idIn (secondId, "SimTest_Track.wav");
                trackCopy = idIn (secondId, "SimTest_Track copy.wav");
                chordAway = idIn (secondId, "SimTest_Chord away.wav");
                check (track > 0 && trackCopy > 0 && chordAway > 0, "the second library was scanned");
                for (const auto id : { track, trackCopy }) library::setUserContentType (model->database(), id, std::string ("track"));
                app = makeMainWindow (*model, juce::File (juce::String ((out / "main-settings.xml").string())));
                app.window->setVisible (true);
                // a track, as All Samples leaves music out
                pressInReview ("Show in Browser", trackCopy);
                checkShown (trackCopy, secondId, "a copy of a track, Review Duplicates > Show in Browser");
                app.clickTab (2);
                app.clickTab (0);
                check (model->selectedId() == trackCopy && model->source().libraryId == secondId, "SV-BETA-011: the Pack builder tab and back keep what is shown and selected");
                away();
                app.showFromSimilarTab (track);
                checkShown (track, secondId, "a copy of a track, the Similar tab's Show in Browser");
                for (int tab = 0; tab < 4; ++tab)
                {
                    app.selectTab (tab);
                    check (app.litTab() == tab, "a command that shows tab " + std::to_string (tab) + " lights it (lit: " + std::to_string (app.litTab()) + ")");
                    away();
                    app.clickTab (tab);
                    app.showFromSimilarTab (reeseId);
                    checkShown (reeseId, 0, "an ordinary sample, from tab " + std::to_string (tab));
                    check (app.litTab() == 0, "then Browse is the lit tab (lit: " + std::to_string (app.litTab()) + ")");
                    app.clickTab (0);
                    check (model->selectedId() == reeseId && model->source().kind == SourceKind::all, "and a click on Browse keeps the sample selected");
                }
                away();
                pressInReview ("Open in Editor", trackCopy);
                step = 32;
                waitFrom = ticks;
                return;
            }
            case 32:
            {
                if (app.editors().empty() && ticks - waitFrom < 50) return;
                const auto open = app.editors();
                const auto said = app.notices();
                check (open == std::vector<std::int64_t> { trackCopy } && said.isEmpty(), "Open in Editor on a copy of a track opens the editor on it" + saidText (said));
                closeAlerts();
                editorsOpen = open.size();
                // the second library's drive goes away: its folder is not there and the catalogue says so
                std::error_code ec;
                fs::rename (second, out / "second-library-away", ec);
                check (! ec, "the second library's folder was taken away");
                setSecondState ("offline");
                model->setOfflineHidden (false);
                away();
                pressInReview ("Show in Browser", chordAway);
                checkShown (chordAway, 0, "an offline copy, \"Hide files that are offline\" off");
                away();
                pressInReview ("Show in Browser", track);
                checkShown (track, secondId, "an offline copy of a track, \"Hide files that are offline\" off");
                model->setOfflineHidden (true);
                for (const auto id : { chordAway, track })
                {
                    away();
                    const auto sourceBefore = model->source();
                    const auto textBefore = model->queryText();
                    const auto selectedBefore = model->selectedId();
                    pressInReview ("Show in Browser", id);
                    const auto s = app.notices();
                    check (s.size() == 1 && s[0].contains ("Hide files that are offline") && s[0].contains ("Smart or Text") && ! s[0].contains ("enabled library"),
                           std::string (id == track ? "an offline copy of a track" : "an offline copy") + ", \"Hide files that are offline\" on: the message names that setting and where it is" + saidText (s));
                    check (model->offlineHidden(), "the person's \"Hide files that are offline\" is still on");
                    check (model->source() == sourceBefore && model->queryText() == textBefore && model->selectedId() == selectedBefore,
                           "what the person was browsing was left as it was");
                    closeAlerts();
                }
                app.showFromSimilarTab (chordAway);
                {
                    const auto s = app.notices();
                    check (s.size() == 1 && s[0].contains ("Hide files that are offline") && model->offlineHidden(), "the same from the Similar tab" + saidText (s));
                }
                closeAlerts();
                setSecondState ("offline");
                app.review (chordAway)->refreshNow (chordAway);
                app.review (chordAway)->press ("Open in Editor", chordAway);
                step = 33;
                waitFrom = ticks;
                return;
            }
            case 33:   // the editor's words for a file it cannot open: offline by each way in, then a missing file
            {
                if (lateNotices.isEmpty()) lateNotices = app.notices();
                if (lateNotices.isEmpty() && ticks - waitFrom < 50) return;
                const juce::String offline = "SimTest_Chord away.wav is on a drive that is not connected. Connect the drive and try again.";
                const juce::String missing = "SimTest_Chord away.wav was not found where the library expects it. Rescan the library.";
                static const char* ways[] = { "Open in Editor on an offline copy, while the list hides it", "Command-E on an offline copy",
                                              "a double-click on an offline copy", "Command-E on a file that is missing" };
                check (lateNotices.size() == 1 && lateNotices[0] == (opening < 3 ? offline : missing) && app.editors().size() == editorsOpen,
                       std::string (ways[opening]) + ": said in plain words, and no editor opens" + saidText (lateNotices));
                closeAlerts();
                lateNotices.clear();
                if (++opening < 4)
                {
                    if (opening < 3) setSecondState ("offline");      // the app may have looked at its volumes meanwhile
                    if (opening == 1) { model->setOfflineHidden (false); app.showFromSimilarTab (chordAway); }
                    if (opening == 3)
                    {
                        std::error_code ec, ec2;       // the drive is back, without this one file
                        fs::rename (out / "second-library-away", second, ec);
                        fs::rename (second / "SimTest_Chord away.wav", out / "SimTest_Chord taken.wav", ec2);
                        check (! ec && ! ec2, "the folder is back, and one file was taken out of it");
                        setSecondState ("online");
                    }
                    check (model->selectedId() == chordAway, "the copy is the selected row");
                    (void) app.notices();
                    if (opening == 2) app.doubleClick(); else app.commandE();
                    waitFrom = ticks;
                    return;
                }
                step = 34;
                return;
            }
            case 34:
            {
                // the file is back too; the library is then really disabled, with the review still listing its files
                std::error_code ec;
                fs::rename (out / "SimTest_Chord taken.wav", second / "SimTest_Chord away.wav", ec);
                auto* review = app.review (chordAway);
                review->refreshNow (chordAway);
                model->setLibraryEnabled (secondId, false);
                away();
                const auto sourceBefore = model->source();
                review->press ("Show in Browser", chordAway);
                auto s = app.notices();
                check (s.size() == 1 && s[0].contains ("no longer in an enabled library") && model->source() == sourceBefore,
                       "a disabled library: said so, and the browser stays where it was" + saidText (s));
                closeAlerts();
                app.showFromSimilarTab (987654321);
                s = app.notices();
                check (s.size() == 1 && ! s[0].contains ("enabled library"), "a file that is not in the library at all is not called disabled" + saidText (s));
                closeAlerts();
                model->setLibraryEnabled (secondId, true);
                step = 35;
                return;
            }
            case 35:   // Review Duplicates is open while a library is removed and another is added
            {
                if (model->scanRunning()) return;
                auto* review = app.review (trackCopy);
                review->refreshNow (trackCopy);
                check (listed (*review, track) && listed (*review, trackCopy) && listed (*review, chordAway), "Review Duplicates is open and lists the second library's copies");
                model->removeLibrary (secondId);
                std::error_code ec;
                const bool ok = writeWav (out / "third-library" / "SimTest_Third.wav", reeseAt (-4.0), rate);
                fs::copy_file (out / "third-library" / "SimTest_Third.wav", out / "third-library" / "SimTest_Third copy.wav", ec);
                fs::copy_file (out / "third-library" / "SimTest_Third.wav", out / "third-library" / "SimTest_Third again.wav", ec);
                thirdId = model->addLibrary (out / "third-library");
                check (ok && ! ec && thirdId > 0, "that library was removed and another one added");
                step = 36;
                return;
            }
            case 36:
            {
                auto* review = app.window ? app.reviewWindow() : nullptr;
                if (model->scanRunning() || review == nullptr || review->loading()) return;
                const std::int64_t removed[] = { track, trackCopy, chordAway };
                // as the window is now, not read again by the test: the removal itself must have made it read again
                check (! listed (*review, track) && ! listed (*review, trackCopy) && ! listed (*review, chordAway), "the open window no longer lists the removed copies");
                review->refreshNow (idIn (thirdId, "SimTest_Third.wav"));
                bool own = true;
                for (const auto& g : review->review().groups)
                    for (const auto& c : g.copies)
                    {
                        auto q = model->database().prepare ("SELECT uuid FROM sample_files WHERE id = ?");
                        q.bind (1, c.sampleId);
                        own = own && q.step() && q.text (0) == c.uuid;
                    }
                check (own && listed (*review, idIn (thirdId, "SimTest_Third.wav")), "it lists the new library's copies, each under its own identity");
                bool reused = false;
                {
                    auto q = model->database().prepare ("SELECT id FROM sample_files WHERE library_id = ?");
                    q.bind (1, thirdId);
                    while (q.step()) for (const auto id : removed) reused = reused || q.int64 (0) == id;
                }
                check (! reused, "no new sample was given a removed one's id (ADR-0036)");
                away();
                selectedThen = model->selectedId();
                sourceThen = model->source();
                (void) app.notices();
                // the buttons, and what they call with an id a stale list would still hold
                for (const auto id : removed)
                {
                    for (const char* b : { "Listen", "Show in Browser", "Open in Editor" }) review->press (b, id);
                    review->onShowInBrowser (id);
                    review->onOpenInEditor (id);
                }
                step = 37;
                waitFrom = ticks;
                return;
            }
            case 37:
            {
                if (ticks - waitFrom < 10) return;         // an editor would open from a worker
                const auto s = app.notices();
                bool words = s.size() == 6;
                for (const auto& x : s) words = words && x == "This file is no longer in the library. Refresh the list you came from.";
                check (words, "each removed copy is said to be no longer in the library" + saidText (s));
                check (model->selectedId() == selectedThen && model->source() == sourceThen && app.editors().size() == editorsOpen,
                       "and no button reached another file: the selection, the list and the open editors are as they were");
                closeAlerts();
                bool same = true;
                for (const auto& [path, h] : before) same = same && fs::exists (path) && fileHash (path) == h;
                check (same && fs::exists (second / "Music" / "SimTest_Track.wav"), "no file of the first library was changed by any of it, and the removed library's files are still on disk");
                app = {};
                finish();
                return;
            }
            default: return;
        }
    }
    void finish()
    {
        stopTimer();
        std::fprintf (stdout, "%d check(s) failed\n", failures);
        std::fflush (stdout);
        const int rc = failures == 0 ? 0 : 1;
        juce::MessageManager::callAsync ([this, rc] { done (rc); });
    }

    std::function<void (int)> done;
    fs::path out, lib;
    std::map<std::string, sv::Hash128> before;
    std::unique_ptr<AppModel> model;
    std::unique_ptr<Inspector> inspector;
    std::unique_ptr<DuplicateReviewWindow> reviewWindow;
    MakeMainWindow makeMainWindow;
    MainWindowAccess app;
    fs::path second;
    std::int64_t secondId = 0, track = 0, trackCopy = 0, chordAway = 0;
    std::int64_t shownId = 0, openedId = 0;
    std::unique_ptr<juce::DocumentWindow> window;
    std::vector<std::int64_t> matchesBefore;
    std::int64_t libraryId = 0, reeseId = 0, copy = 0, tagged = 0, gain = 0, r48 = 0, up2 = 0, note3 = 0;
    int step = 0, ticks = 0, failures = 0, seenQueries = 0;
};

SimilaritySelfTest::SimilaritySelfTest (const juce::StringArray& args, MakeMainWindow makeWindow, std::function<void (int)> finish)
    : impl (std::make_unique<Impl> (args, std::move (makeWindow), std::move (finish))) {}
SimilaritySelfTest::~SimilaritySelfTest() = default;

} // namespace sv::gui
