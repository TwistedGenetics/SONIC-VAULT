#include "Synthetic.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include <cmath>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <random>
#include <vector>

namespace svault {
namespace fs = std::filesystem;

namespace {
constexpr double kPi = 3.14159265358979323846;
struct Kind { const char* word; const char* slug; const char* folder; bool loop; bool pitched; double minDur, maxDur; };
const Kind kinds[] = {
    { "Kick", "drums.kick", "Drums/Kicks", false, false, 0.15, 0.9 },      { "Snare", "drums.snare", "Drums/Snares", false, false, 0.1, 0.6 },
    { "Hat_Closed", "drums.hihat", "Drums/Hats", false, false, 0.05, 0.3 }, { "Clap", "drums.percussion", "Drums/Claps", false, false, 0.1, 0.5 },
    { "Reese_Bass", "bass.reese", "Bass/Reese", false, true, 1.0, 4.0 },    { "Sub_Bass", "bass.sub", "Bass/Sub", false, true, 0.5, 3.0 },
    { "808_Bass", "bass.808", "Bass/808", false, true, 0.5, 3.0 },          { "Neuro_Growl", "bass.neuro", "Bass/Neuro", false, true, 0.5, 2.0 },
    { "Amen_Break", "loop.break", "Loops/Breaks", true, false, 2.0, 6.0 },  { "Think_Break", "loop.break", "Loops/Breaks", true, false, 2.0, 6.0 },
    { "Drum_Loop", "loop.drum", "Loops/Drums", true, false, 2.0, 8.0 },     { "Pad", "instrument.pad", "Instruments/Pads", false, true, 2.0, 8.0 },
    { "Vocal_Chop", "vocals", "Vocals", false, true, 0.2, 1.5 },            { "Riser", "fx", "FX", false, false, 1.0, 6.0 },
};
const char* adjectives[] = { "Dark", "Rolling", "Dusty", "Heavy", "Deep", "Gritty", "Warm", "Hollow", "Punchy", "Wide", "Analogue", "Clean" };
const char* genres[] = { "Jungle", "DnB", "UKG", "Speed_Garage", "Neuro", "Liquid", "Breakbeat" };
const char* notes[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };

std::string makeName (std::mt19937& g, const Kind& k, int index, int& bpmOut, int& rootOut)
{
    std::uniform_int_distribution<int> a (0, 11), gen (0, 6), bpm (160, 178), note (0, 11), oct (0, 2);
    std::string n = std::string (adjectives[a (g)]) + "_" + (index % 3 == 0 ? std::string (genres[gen (g)]) + "_" : "") + k.word;
    bpmOut = 0; rootOut = -1;
    if (k.pitched) { const int pc = note (g); const int o = oct (g); rootOut = (o + 2) * 12 + pc; n += std::string ("_") + notes[pc] + std::to_string (o); }
    if (k.loop) { bpmOut = bpm (g); n += "_" + std::to_string (bpmOut); }
    n += "_" + std::to_string (index + 1);
    return n;
}

void writeWav16 (const fs::path& file, const std::vector<float>& x, int rate)
{
    std::string d;
    auto p16 = [&] (std::uint16_t v) { d += (char) (v & 255); d += (char) (v >> 8); };
    auto p32 = [&] (std::uint32_t v) { for (int i = 0; i < 4; ++i) d += (char) ((v >> (8 * i)) & 255); };
    d += "RIFF"; p32 ((std::uint32_t) (36 + x.size() * 2)); d += "WAVEfmt "; p32 (16); p16 (1); p16 (1); p32 ((std::uint32_t) rate);
    p32 ((std::uint32_t) rate * 2); p16 (2); p16 (16); d += "data"; p32 ((std::uint32_t) (x.size() * 2));
    for (float f : x) p16 ((std::uint16_t) (std::int16_t) std::lround (std::max (-1.0f, std::min (1.0f, f)) * 32767));
    fs::create_directories (file.parent_path());
    std::ofstream (file, std::ios::binary).write (d.data(), (std::streamsize) d.size());
}

/** Interleaved 16-bit WAV with any channel count. */
void writeWavInterleaved (const fs::path& file, const std::vector<float>& x, int rate, int channels)
{
    std::string d;
    auto p16 = [&] (std::uint16_t v) { d += (char) (v & 255); d += (char) (v >> 8); };
    auto p32 = [&] (std::uint32_t v) { for (int i = 0; i < 4; ++i) d += (char) ((v >> (8 * i)) & 255); };
    d += "RIFF"; p32 ((std::uint32_t) (36 + x.size() * 2)); d += "WAVEfmt "; p32 (16); p16 (1); p16 ((std::uint16_t) channels); p32 ((std::uint32_t) rate);
    p32 ((std::uint32_t) (rate * 2 * channels)); p16 ((std::uint16_t) (2 * channels)); p16 (16); d += "data"; p32 ((std::uint32_t) (x.size() * 2));
    for (float f : x) p16 ((std::uint16_t) (std::int16_t) std::lround (std::max (-1.0f, std::min (1.0f, f)) * 32767));
    fs::create_directories (file.parent_path());
    std::ofstream (file, std::ios::binary).write (d.data(), (std::streamsize) d.size());
}

std::vector<float> render (std::mt19937& g, const Kind& k, double seconds, int rootMidi, int rate)
{
    const auto n = (std::size_t) (seconds * rate);
    std::vector<float> x (n);
    std::uniform_real_distribution<float> u (-1, 1);
    const double hz = rootMidi >= 0 ? 440.0 * std::pow (2.0, (rootMidi - 69) / 12.0) : 55.0;
    double ph = 0, ph2 = 0;
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / rate;
        double v;
        if (std::string (k.slug).rfind ("drums", 0) == 0) v = (std::sin (2 * kPi * 50 * t * (1 + 2 * std::exp (-t * 40))) * 0.8 + u (g) * 0.3) * std::exp (-t * 12);
        else if (k.loop) { const double beat = std::fmod (t * 170 / 60.0, 1.0); v = u (g) * 0.6 * std::exp (-beat * 9) + std::sin (2 * kPi * 55 * t) * 0.3 * std::exp (-beat * 6); }
        else if (k.pitched) { ph += hz / rate; ph2 += hz * 1.007 / rate; v = 0.35 * ((2 * std::fmod (ph, 1.0) - 1) + (2 * std::fmod (ph2, 1.0) - 1)); }
        else v = u (g) * 0.5 * std::min (1.0, t / seconds);
        const double fade = std::min (1.0, std::min (t / 0.003, (seconds - t) / 0.01));
        x[i] = (float) (v * fade);
    }
    return x;
}
} // namespace

void generateLibrary (const fs::path& root, int count, unsigned seed)
{
    std::mt19937 g (seed);
    std::uniform_int_distribution<int> pick (0, (int) std::size (kinds) - 1);
    for (int i = 0; i < count; ++i)
    {
        const Kind& k = kinds[pick (g)];
        int bpm, rootMidi;
        const std::string name = makeName (g, k, i, bpm, rootMidi);
        std::uniform_real_distribution<double> dur (k.minDur, std::min (k.maxDur, 1.0));   // kept short: benchmark files
        const int pack = i / 500;
        writeWav16 (root / ("Pack " + std::to_string (pack + 1)) / k.folder / (name + ".wav"), render (g, k, dur (g), rootMidi, 44100), 44100);
    }
}

void generateShowcase (const fs::path& root)
{
    // The sample names shown in the approved Concept 2 mockup, with generated audio.
    struct S { const char* path; const char* kind; int root; double secs; };
    const S items[] = {
        { "Analogue Breaks Archive/Breaks/170/Amen_Break_Chopped_170.wav", "Amen_Break", -1, 5.65 },
        { "Analogue Breaks Archive/Breaks/136/Think_Break_Dusty_136.wav", "Think_Break", -1, 7.06 },
        { "Jungle Bass Vol 2/Reese/Dark_Jungle_Reese_Bass_F#1_174.wav", "Reese_Bass", 30, 2.0 },
        { "Jungle Bass Vol 2/Reese/Reese_Wide_Detuned_G1_172.wav", "Reese_Bass", 31, 3.1 },
        { "Jungle Bass Vol 2/Donk/Dread_Bass_Donk_G1_172.wav", "Neuro_Growl", 31, 0.95 },
        { "Jungle Bass Vol 2/Sub/Sub_Bass_808_Long_A1.wav", "808_Bass", 33, 3.2 },
        { "Speed Garage Essentials/Bass/Speed_Garage_Organ_Bass_G#1_130.wav", "Sub_Bass", 32, 3.56 },
        { "Jungle Bass Vol 2/Reese/Reese_Hollow_Rolling_F#1.wav", "Reese_Bass", 30, 4.25 },
        { "Neuro Toolkit/Bass/Neuro_Growl_E1_174.wav", "Neuro_Growl", 28, 1.6 },
        { "Drum Hits/Kicks/Kick_Jungle_Punchy_01.wav", "Kick", -1, 0.4 },
        { "Drum Hits/Snares/Snare_Rimshot_Tight_03.wav", "Snare", -1, 0.3 },
        { "Drum Hits/Hats/Hat_Closed_Dusty_02.wav", "Hat_Closed", -1, 0.12 },
    };
    std::mt19937 g (42);
    for (auto& s : items)
    {
        const Kind* k = &kinds[0];
        for (auto& kk : kinds) if (std::string (kk.word) == s.kind) k = &kk;
        writeWav16 (root / sv::utf8ToPath (s.path), render (g, *k, s.secs, s.root, 44100), 44100);
    }
}

void seedShowcaseCollections (sv::db::Database& db)
{
    const auto now = sv::nowIso();
    sv::db::Transaction t (db);
    int order = 0;
    auto node = [&] (std::optional<std::int64_t> parent, const char* kind, const char* name, const char* colour, const char* icon)
    {
        std::optional<std::int64_t> iconId;
        if (icon)
        {
            db.prepare ("INSERT OR IGNORE INTO icons (kind, builtin_key, created_at) VALUES ('builtin', ?1, ?2)").bind (1, icon).bind (2, now).exec();
            iconId = db.scalarInt ("SELECT id FROM icons WHERE builtin_key = '" + std::string (icon) + "'");
        }
        char key[16]; std::snprintf (key, sizeof key, "a%04d", order++);
        auto st = db.prepare ("INSERT INTO collection_nodes (uuid, parent_id, kind, name, colour, icon_id, sort_key, created_at, updated_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?8)");
        st.bind (1, sv::newUuid()).bindOpt (2, parent).bind (3, kind).bind (4, name);
        if (colour) st.bind (5, colour); else st.bindNull (5);
        st.bindOpt (6, iconId).bind (7, key).bind (8, now).exec();
        return db.lastInsertId();
    };
    auto add = [&] (std::int64_t nodeId, const char* like)
    {
        db.prepare ("INSERT INTO collection_items (node_id, item_kind, sample_id, sort_key, added_at) SELECT ?1, 'original', id, 'a', ?2 FROM sample_files WHERE filename LIKE ?3")
            .bind (1, nodeId).bind (2, now).bind (3, like).exec();
    };
    const auto projects = node (std::nullopt, "group", "My projects", nullptr, nullptr);
    const auto dj = node (projects, "song_project", "Dark Jungle Track 001", "#33B9A9", nullptr);
    add (node (dj, "folder", "Kicks", nullptr, nullptr), "Kick%");
    add (node (dj, "folder", "Snares", nullptr, nullptr), "Snare%");
    const auto breaks = node (dj, "folder", "Breaks", nullptr, nullptr);
    add (breaks, "%Break%");
    add (node (dj, "folder", "Bass", nullptr, nullptr), "%Reese%");
    node (dj, "folder", "Atmospheres", nullptr, nullptr);
    node (dj, "folder", "Vocals", nullptr, nullptr);
    const auto sg = node (projects, "song_project", "Speed Garage Track 002", "#A596F5", nullptr);
    add (node (sg, "folder", "Bass", nullptr, nullptr), "Speed_Garage%");
    db.exec ("UPDATE collection_nodes SET collapsed = 1 WHERE name = 'Speed Garage Track 002'");
    const auto packs = node (std::nullopt, "group", "Sample pack projects", nullptr, nullptr);
    const auto vol = node (packs, "pack_project", "TG Jungle Vol. 1", "#F2AE45", nullptr);
    add (node (vol, "folder", "Reese Bass", nullptr, nullptr), "%Reese%");
    add (node (vol, "folder", "Sub Bass", nullptr, nullptr), "Sub_Bass%");
    add (node (vol, "folder", "Breakbeats", nullptr, nullptr), "%Break%");
    const auto smart = node (std::nullopt, "group", "Smart folders", nullptr, nullptr);
    for (auto [name, text] : { std::pair { "Breaks 165\xE2\x80\x93" "180 BPM", "breaks 165-180" }, std::pair { "Bass in F#", "bass F#" } })
    {
        const auto id = node (smart, "smart_folder", name, "#6BBBF3", nullptr);
        db.prepare ("INSERT INTO saved_queries (node_id, name, query_json, created_at, updated_at) VALUES (?1, ?2, ?3, ?4, ?4)")
            .bind (1, id).bind (2, name).bind (3, std::string ("{\"text\":\"") + text + "\"}").bind (4, now).exec();
    }
    db.exec ("UPDATE sample_user SET rating = rating"); // no-op; ratings below
    for (auto [like, stars] : { std::pair { "Amen%", 5 }, std::pair { "Think%", 4 }, std::pair { "Dark_Jungle%", 4 }, std::pair { "Reese_Wide%", 3 },
                                std::pair { "Dread%", 5 }, std::pair { "Sub_Bass%", 4 }, std::pair { "Speed%", 4 }, std::pair { "Neuro%", 4 } })
        db.prepare ("INSERT INTO sample_user (sample_id, rating, updated_at) SELECT id, ?1, ?2 FROM sample_files WHERE filename LIKE ?3 "
                    "ON CONFLICT (sample_id) DO UPDATE SET rating = excluded.rating").bind (1, stars).bind (2, now).bind (3, like).exec();
    t.commit();
}

namespace {
// Packs of 1,000 rows each carry a genre in their folder name, as real libraries do ("Jungle Pack 3").
const char* packGenreSlugs[] = { "jungle", "drum-bass", "uk-garage", "speed-garage", "breakbeat", "dubstep", "techno" };
const char* packGenreNames[] = { "Jungle", "Drum and Bass", "UK Garage", "Speed Garage", "Breakbeat", "Dubstep", "Techno" };
} // namespace

std::vector<SyntheticRow> syntheticTruth (int count, unsigned seed)
{
    // The random sequence is the one generateRows has always used (seed 1 gives the same names,
    // tempos, notes and durations as before); only the genre is new, and it is not random.
    std::mt19937 g (seed);
    std::uniform_int_distribution<int> pick (0, (int) std::size (kinds) - 1), rating (0, 5), clip (0, 40);
    std::uniform_real_distribution<double> unit (0, 1);
    std::vector<SyntheticRow> rows;
    rows.reserve ((std::size_t) count);
    for (int i = 0; i < count; ++i)
    {
        SyntheticRow r;
        r.kind = pick (g);
        const Kind& k = kinds[r.kind];
        int bpm, root;
        const std::string name = makeName (g, k, i, bpm, root);
        r.slug = k.slug;
        r.adjective = name.substr (0, name.find ('_'));
        r.genre = packGenreSlugs[(i / 1000) % (int) std::size (packGenreSlugs)];
        r.bpm = bpm; r.rootMidi = root;
        const int rate = unit (g) < 0.7 ? 44100 : 48000, bits = unit (g) < 0.6 ? 24 : 16;
        (void) rate; (void) bits;
        const double secs = k.minDur + unit (g) * (k.maxDur - k.minDur);
        r.durationMs = (std::int64_t) (secs * 1000);
        (void) unit (g); (void) clip (g);                       // peak and clip draws, as in generateRows
        if (i % 7 == 0) { (void) rating (g); r.favourite = i % 21 == 0; }
        rows.push_back (r);
    }
    return rows;
}

std::vector<SyntheticRow> generateRows (sv::db::Database& db, int count, unsigned seed)
{
    std::mt19937 g (seed);
    std::uniform_int_distribution<int> pick (0, (int) std::size (kinds) - 1), rating (0, 5), clip (0, 40);
    std::uniform_real_distribution<double> unit (0, 1);
    const auto now = sv::nowIso();
    sv::db::Transaction t (db);
    db.exec ("INSERT INTO volumes (name, last_mount_path, state) VALUES ('Synthetic', '/synthetic', 'offline')");
    const auto vol = db.lastInsertId();
    db.prepare ("INSERT INTO libraries (uuid, name, volume_id, root_rel_path, state, added_at) VALUES (?1, 'Synthetic', ?2, 'bench', 'offline', ?3)")
        .bind (1, sv::newUuid()).bind (2, vol).bind (3, now).exec();
    const auto lib = db.lastInsertId();
    db.prepare ("INSERT INTO folders (library_id, name, rel_path, depth) VALUES (?1, 'Synthetic', '', 0)").bind (1, lib).exec();
    std::map<std::string, std::int64_t> folders, taxa, genreTaxa;
    { auto st = db.prepare ("SELECT id, slug FROM taxonomy WHERE kind = 'category'"); while (st.step()) taxa[st.text (1)] = st.int64 (0); }
    { auto st = db.prepare ("SELECT id, slug FROM taxonomy WHERE kind = 'genre'"); while (st.step()) genreTaxa[st.text (1)] = st.int64 (0); }
    auto folderId = [&] (const std::string& rel)
    {
        if (auto it = folders.find (rel); it != folders.end()) return it->second;
        db.prepare ("INSERT INTO folders (library_id, name, rel_path, depth) VALUES (?1, ?2, ?3, 1)").bind (1, lib).bind (2, rel).bind (3, rel).exec();
        return folders[rel] = db.lastInsertId();
    };
    auto insS = db.prepare ("INSERT INTO sample_files (uuid, library_id, folder_id, rel_path, filename, extension, size_bytes, mtime_ns, content_hash, audio_hash,"
                            " container, codec, sample_rate, bit_depth, is_float, channels, frames, duration_ms, status, scan_stage, first_seen_at, last_seen_at,"
                            " content_type, id)"
                            " VALUES (?1, ?2, ?3, ?4, ?5, 'wav', ?6, 0, ?7, ?7, 'wav', ?8, ?9, ?10, 0, ?11, ?12, ?13, 'analysed', 3, ?14, ?14, ?15, ?16)");
    auto nextId = sv::db::nextRowId (db, sv::db::KeptIds::samples);
    auto insL = db.prepare ("INSERT INTO sample_labels (sample_id, taxon_id, state, source, confidence, is_primary, updated_at) VALUES (?1, ?2, 'active', ?3, ?4, ?5, ?6)");
    auto insA = db.prepare ("INSERT INTO sample_attributes (sample_id, attr_key, value_num, source, confidence, updated_at) VALUES (?1, ?2, ?3, 'filename', 0.7, ?4)");
    auto insF = db.prepare ("INSERT INTO sample_features (sample_id, algo_version, analysed_at, peak_dbfs, clipped_samples, pitch_gate) VALUES (?1, 'features/1.0.0', ?2, ?3, ?4, 'ok')");
    auto insU = db.prepare ("INSERT INTO sample_user (sample_id, rating, favourite, updated_at) VALUES (?1, ?2, ?3, ?4)");
    std::vector<SyntheticRow> truth;
    truth.reserve ((std::size_t) count);
    for (int i = 0; i < count; ++i)
    {
        SyntheticRow tr;
        tr.kind = pick (g);
        const Kind& k = kinds[tr.kind];
        int bpm, root;
        const std::string stem = makeName (g, k, i, bpm, root);
        const std::string name = stem + ".wav";
        const int pack = i / 1000;
        const int gi = pack % (int) std::size (packGenreSlugs);
        const std::string folder = std::string (packGenreNames[gi]) + " Pack " + std::to_string (pack + 1) + "/" + k.folder;
        const int rate = unit (g) < 0.7 ? 44100 : 48000, bits = unit (g) < 0.6 ? 24 : 16, ch = k.pitched || k.loop ? 2 : 1;
        const double secs = k.minDur + unit (g) * (k.maxDur - k.minDur);
        const auto h = sv::xxh3_128 (name.data(), name.size());
        const char* type = k.loop ? (std::string (k.slug) == "loop.break" ? "break" : "loop") : "one_shot";
        insS.bind (1, sv::newUuid()).bind (2, lib).bind (3, folderId (folder)).bind (4, folder + "/" + name).bind (5, name)
            .bind (6, (std::int64_t) (secs * rate * ch * bits / 8)).bindBlob (7, h.bytes.data(), 16).bind (8, "pcm_s" + std::to_string (bits))
            .bind (9, rate).bind (10, bits).bind (11, ch).bind (12, (std::int64_t) (secs * rate)).bind (13, (std::int64_t) (secs * 1000)).bind (14, now)
            .bind (15, type).bind (16, nextId).exec();
        const auto id = nextId++;
        const auto taxon = taxa.find (k.slug);
        if (taxon == taxa.end()) throw sv::db::Error (std::string ("synthetic generator: unknown taxonomy slug ") + k.slug);
        insL.bind (1, id).bind (2, taxon->second).bind (3, "filename").bind (4, 0.7).bind (5, 1).bind (6, now).exec();
        const auto genre = genreTaxa.find (packGenreSlugs[gi]);
        if (genre == genreTaxa.end()) throw sv::db::Error (std::string ("synthetic generator: unknown genre slug ") + packGenreSlugs[gi]);
        insL.bind (1, id).bind (2, genre->second).bind (3, "folder").bind (4, 0.5).bind (5, 0).bind (6, now).exec();
        if (bpm) insA.bind (1, id).bind (2, "bpm").bind (3, (double) bpm).bind (4, now).exec();
        if (root >= 0) insA.bind (1, id).bind (2, "root_note").bind (3, (double) root).bind (4, now).exec();
        insF.bind (1, id).bind (2, now).bind (3, -unit (g) * 12).bind (4, clip (g) == 0 ? 12 : 0).exec();
        bool fav = false;
        if (i % 7 == 0) { fav = i % 21 == 0; insU.bind (1, id).bind (2, rating (g)).bind (3, fav ? 1 : 0).bind (4, now).exec(); }
        sv::library::refreshSearchText (db, id);
        tr.slug = k.slug; tr.genre = packGenreSlugs[gi]; tr.adjective = stem.substr (0, stem.find ('_'));
        tr.bpm = bpm; tr.rootMidi = root; tr.durationMs = (std::int64_t) (secs * 1000); tr.favourite = fav;
        truth.push_back (tr);
    }
    t.commit();
    return truth;
}

std::int64_t expectedMatches (const std::vector<SyntheticRow>& truth, const std::string& name)
{
    // The intended meaning of each standard query, written against the generator's record. A search
    // that returns a different number fails, however fast it is (SV-R21).
    auto starts = [] (const std::string& s, const char* p) { return s.rfind (p, 0) == 0; };
    std::function<bool (const SyntheticRow&)> want;
    if (name == "browse all, first page") want = [] (const SyntheticRow&) { return true; };
    else if (name == "drum loops 165-180 BPM") want = [&] (const SyntheticRow& r) { return starts (r.slug, "loop.drum") && r.bpm >= 165 && r.bpm <= 180; };
    else if (name == "dark reese bass F#") want = [&] (const SyntheticRow& r) { return r.adjective == "Dark" && starts (r.slug, "bass.reese") && r.rootMidi >= 0 && r.rootMidi % 12 == 6; };
    else if (name == "short kicks (< 300 ms)") want = [&] (const SyntheticRow& r) { return starts (r.slug, "drums.kick") && r.durationMs <= 300; };
    else if (name == "text: amen") want = [] (const SyntheticRow& r) { return kinds[r.kind].word == std::string ("Amen_Break"); };
    else if (name == "jungle bass & breaks around 170")
        want = [&] (const SyntheticRow& r) { return r.genre == "jungle" && (starts (r.slug, "bass") || starts (r.slug, "loop.break")) && r.bpm >= 160 && r.bpm <= 180; };
    else if (name == "favourites") want = [] (const SyntheticRow& r) { return r.favourite; };
    else return -1;
    std::int64_t n = 0;
    for (const auto& r : truth) n += want (r) ? 1 : 0;
    return n;
}

void generateWaveformSet (const fs::path& root)
{
    constexpr double pi = 3.14159265358979323846;
    const int R = 44100;
    std::mt19937 g (3);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    auto env = [] (double t, double tau) { return (float) std::exp (-t / tau); };
    {
        std::vector<float> x (10000, 0.0f); x[4321] = 1.0f; x[7000] = -0.7f;
        writeWavInterleaved (root / "Impulse_Single_Sample.wav", x, R, 1);
    }
    {
        std::vector<float> x;
        for (int i = 0; i < (int) (0.12 * R); ++i) { const float e = env (i / (double) R, 0.015); x.push_back (0.9f * e * u (g)); x.push_back (0.7f * e * u (g)); }
        writeWavInterleaved (root / "Hat_Closed_Stereo_Noise.wav", x, R, 2);
    }
    {
        std::vector<float> x;
        for (int i = 0; i < (int) (0.3 * R); ++i) { const double t = i / (double) R; x.push_back ((float) (0.6 * env (t, 0.06) * u (g) + 0.5 * env (t, 0.08) * std::sin (2 * pi * 180 * t))); }
        writeWavInterleaved (root / "Snare_Crack.wav", x, R, 1);
    }
    {
        std::vector<float> x; double ph = 0;
        for (int i = 0; i < (int) (0.5 * R); ++i)
        { const double t = i / (double) R, f = 45 + 105 * std::exp (-t / 0.03); ph += 2 * pi * f / R; x.push_back ((float) (0.95 * env (t, 0.25) * (std::sin (ph) + (t < 0.004 ? 0.4 : 0.0)))); }
        writeWavInterleaved (root / "Kick_Sweep_Asymmetric.wav", x, R, 1);
    }
    {
        std::vector<float> x;
        for (int i = 0; i < 3 * R; ++i) { const double t = i / (double) R; x.push_back ((float) (0.9 * env (t, 1.2) * std::sin (2 * pi * 45 * t))); }
        writeWavInterleaved (root / "808_Long_Decay.wav", x, R, 1);
    }
    {
        auto saw = [] (double f, double t) { const double v = f * t; return 2.0 * (v - std::floor (v + 0.5)); };
        std::vector<float> x;
        for (int i = 0; i < 4 * R; ++i) { const double t = i / (double) R; x.push_back ((float) (0.35 * (saw (55.0, t) + saw (55.5, t)))); x.push_back ((float) (0.35 * (saw (54.5, t) + saw (55.2, t)))); }
        writeWavInterleaved (root / "Reese_Stereo_Detuned.wav", x, R, 2);
    }
    {
        std::vector<float> x ((size_t) (5.5 * R), 0.0f);
        const char pattern[] = "KHSHKKSHKHSHKKSH";
        for (int h = 0; h < 16; ++h)
        {
            const int at = (int) (h * 5.5 / 16 * R);
            for (int i = 0; i < 12000 && at + i < (int) x.size(); ++i)
            {
                const double t = i / (double) R;
                x[(size_t) (at + i)] += pattern[h] == 'K' ? (float) (0.9 * env (t, 0.08) * std::sin (2 * pi * 60 * t))
                                      : pattern[h] == 'S' ? (float) (0.8 * env (t, 0.05) * u (g)) : (float) (0.4 * env (t, 0.01) * u (g));
            }
        }
        writeWavInterleaved (root / "Break_Amen_Style.wav", x, R, 1);
    }
    {
        std::vector<float> x;
        for (int i = 0; i < R; ++i) { const double v = std::sin (2 * pi * 100 * i / (double) R); x.push_back ((float) std::max (0.0, 0.8 * v)); x.push_back ((float) -std::abs (0.3 * v)); }
        writeWavInterleaved (root / "Asymmetric_Stereo.wav", x, R, 2);
    }
    {
        const int r = 22050;
        const std::int64_t frames = (std::int64_t) 600 * r, click = (std::int64_t) (461.3 * r);
        std::vector<float> x ((size_t) frames);
        for (std::int64_t f = 0; f < frames; ++f)
        {
            const double t = (double) f / r;
            const int second = (int) t;
            x[(size_t) f] = f == click ? -0.95f : second % 10 >= 7 ? 0.0f : (float) (0.5 * std::exp (-(t - second) / 0.4) * std::sin (2 * pi * 220 * t));
        }
        writeWavInterleaved (root / "Long_Recording_10_Minutes.wav", x, r, 1);
    }
}

} // namespace svault
