# Paths built from, or turned into, narrow strings: the whole tree (Stream 3, 22 December 2026)

**Status: implementation-reported.** A search, not a proof: the reviewer has not seen it.

**Why it matters.** On Windows, `std::filesystem::path (std::string)`, `path / std::string` and `path.string()`
use the ANSI code page, not UTF-8. A name with a character outside that code page is then wrong or throws. On
macOS and Linux the narrow encoding is UTF-8, so the same code is correct there. The product is a macOS app;
Windows is a CI platform for the libraries. So these are Windows defects for non-ASCII paths, and none is a
macOS defect. The repository's helpers are `sv::utf8ToPath` and `sv::pathToUtf8` (`sv/core/Util.h`).

**Method.** At `e392b525`, every `.cpp`, `.h` and `.mm` under `app/`, `modules/` and `tools/` (third-party
code left out) was searched by pattern for:
1. a path turned into a narrow string (`.string()`);
2. a path made from a narrow string (`fs::path (...)` from a `std::string` or `toStdString()`);
3. a path joined with a `std::string` expression (`a / (b + "...")`);
4. a file opened from a narrow string;
5. a JUCE path (`getFullPathName()`, a command-line argument) passed on as a `std::string`.

Each hit is listed with its owner by the module ownership register. Lines that only join ASCII constants were
kept in the list when the pattern matched, so some rows are harmless; the owner stream decides. A conversion
hidden behind a function parameter of type `fs::path` (an implicit conversion at the call) is found only where
the argument itself matches a pattern.

**Stream 3's own files** (`modules/sv_export`, `app/gui/ExportSheets.*`): three hits, all on ASCII file
extensions and hexadecimal ids in the render store, changed to the helpers in this branch; and one in the export
self-test. None could carry a non-ASCII name. The two `fopen` hits there are the non-Windows branch beside
`_wfopen`.

**Likely to matter on Windows with a non-ASCII library path** (for Stream 1 to confirm):
`app/Main.cpp` `model.addLibrary (folder.getFullPathName().toStdString(), ...)`, `model.database().backupTo
(f.getFullPathName().toStdString())`; `app/gui/Panels.cpp` `relocateLibrary (..., dir.getFullPathName()
.toStdString(), ...)`; `app/gui/Organisation.cpp` the backup, restore and icon file choosers.

## Stream 1 (former A: app, core libraries, tools): 79 lines

| File:line | Kind | Code |
|---|---|---|
| `app/Main.cpp:61` | path from toStdString() without the helper | `const fs::path out = argValue (args, "--screenshot").toStdString();` |
| `app/Main.cpp:66` | path from toStdString() without the helper | `const fs::path dbFile = argValue (args, "--db").toStdString();` |
| `app/Main.cpp:67` | path from toStdString() without the helper | `const fs::path icons = argValue (args, "--icons").toStdString();` |
| `app/Main.cpp:87` | path from a narrow string | `auto seeded = sv::virt::seedShowcaseOrganisation (organiser, breaks, pool, fs::path (argValue (args, "--user-i` |
| `app/Main.cpp:92` | path from toStdString() without the helper | `o.peaks = argValue (args, "--peaks").toStdString();` |
| `app/Main.cpp:108` | path to narrow string: .string() | `juce::File file (juce::String ((out / (name + ".png")).string()));` |
| `app/Main.cpp:200` | path from a narrow string | `const fs::path cassette = fs::path (argValue (args, "--user-icons").toStdString()) / "user-cassette.png";` |
| `app/Main.cpp:458` | path from toStdString() without the helper | `const fs::path out = argValue (args, "--screenshot").toStdString();` |
| `app/Main.cpp:465` | path from toStdString() without the helper | `o.database = argValue (args, "--db").toStdString();` |
| `app/Main.cpp:466` | path from toStdString() without the helper | `o.peaks = argValue (args, "--peaks").toStdString();` |
| `app/Main.cpp:476` | path from toStdString() without the helper | `const auto select = argValue (args, "--select").toStdString();` |
| `app/Main.cpp:489` | path to narrow string: .string() | `juce::File file (juce::String ((out / (name + ".png")).string()));` |
| `app/Main.cpp:531` | path to narrow string: .string() | `juce::File file (juce::String ((sub / (name + ".png")).string()));` |
| `app/Main.cpp:555` | path to narrow string: .string() | `juce::File file (juce::String ((sub / "analysis-suggestions.png").string()));` |
| `app/Main.cpp:569` | path to narrow string: .string() | `juce::File file (juce::String ((sub / (name + ".png")).string()));` |
| `app/Main.cpp:651` | path from toStdString() without the helper | `out = argValue (args, "--editor-selftest").toStdString();` |
| `app/Main.cpp:653` | path from toStdString() without the helper | `o.database = argValue (args, "--db").toStdString();` |
| `app/Main.cpp:654` | path from toStdString() without the helper | `o.peaks = argValue (args, "--peaks").toStdString();` |
| `app/Main.cpp:660` | path from toStdString() without the helper | `const auto name = args.contains ("--select") ? argValue (args, "--select").toStdString() : std::string ("Amen_` |
| `app/Main.cpp:664` | path to narrow string: .string() | `sourceFile = juce::File (juce::String (model->absolutePath (sampleId).string()));` |
| `app/Main.cpp:789` | path to narrow string: .string() | `juce::FileOutputStream f (juce::File (juce::String ((out / "editor-spectrogram-in-app.png").string())));` |
| `app/Main.cpp:801` | path to narrow string: .string() | `juce::FileOutputStream f (juce::File (juce::String ((out / "editor-in-app.png").string())));` |
| `app/Main.cpp:1187` | path from toStdString() without the helper | `o.database = argValue (args, "--db").toStdString();` |
| `app/Main.cpp:1188` | path from toStdString() without the helper | `o.peaks = argValue (args, "--peaks").toStdString();` |
| `app/Main.cpp:1311` | path from toStdString() without the helper | `out = argValue (args, "--interaction-selftest").toStdString();` |
| `app/Main.cpp:1313` | path from toStdString() without the helper | `o.database = argValue (args, "--db").toStdString();` |
| `app/Main.cpp:1314` | path from toStdString() without the helper | `o.peaks = argValue (args, "--peaks").toStdString();` |
| `app/Main.cpp:1372` | path to narrow string: .string() | `juce::File (juce::String ((out / "interaction.md").string())).replaceWithText (juce::String::fromUTF8 (md.c_st` |
| `app/Main.cpp:1373` | path to narrow string: .string() | `juce::File (juce::String ((out / "interaction.json").string())).replaceWithText (juce::String::fromUTF8 (model` |
| `app/Main.cpp:1417` | path from toStdString() without the helper | `out = argValue (args, "--evidence-selftest").toStdString();` |
| `app/Main.cpp:1419` | path from toStdString() without the helper | `o.database = argValue (args, "--db").toStdString();` |
| `app/Main.cpp:1420` | path from toStdString() without the helper | `o.peaks = argValue (args, "--peaks").toStdString();` |
| `app/Main.cpp:1477` | path to narrow string: .string() | `juce::File (juce::String ((out / "evidence.md").string())).replaceWithText (juce::String::fromUTF8 (md.c_str()` |
| `app/Main.cpp:1478` | path to narrow string: .string() | `juce::File (juce::String ((out / "evidence.json").string())).replaceWithText (juce::String::fromUTF8 (js.c_str` |
| `app/Main.cpp:1652` | path to narrow string: .string() | `juce::File (juce::String ((out / "library-health.md").string())).replaceWithText (juce::String::fromUTF8 (heal` |
| `app/Main.cpp:2013` | path to narrow string: .string() | `<< "Library database, settings and log: " << juce::String (sv::platform::appDataFolder().string()) << "\n"` |
| `app/Main.cpp:2014` | path to narrow string: .string() | `<< "Waveform cache: " << juce::String (sv::platform::cacheFolder().string()) << "\n\n"` |
| `app/Main.cpp:2323` | path from toStdString() without the helper | `if (fc.getResult() != juce::File() && content) OrganisationBackupDialog::showRestore (*content, model, fc.getR` |
| `app/Main.cpp:2369` | path to narrow string: .string() | `case 43: juce::File (juce::String (sv::platform::appDataFolder().string())).revealToUser(); return;` |
| `app/Main.cpp:2407` | path from toStdString() without the helper | `try { model.database().backupTo (f.getFullPathName().toStdString()); }` |
| `app/Main.cpp:2449` | path from toStdString() without the helper | `try { model.addLibrary (folder.getFullPathName().toStdString(), r == 2 ? "reference" : r == 3 ? "mixed" : "sam` |
| `app/Main.cpp:2533` | path to narrow string: .string() | `const juce::File dir (juce::String (folder.string()));` |
| `app/Main.cpp:2537` | path to narrow string: .string() | `throw std::runtime_error ("could not write to " + folder.string());` |
| `app/Main.cpp:2656` | path from toStdString() without the helper | `out = argValue (args, "--integration-selftest").toStdString();` |
| `app/Main.cpp:2659` | path from toStdString() without the helper | `o.database = argValue (args, "--db").toStdString();` |
| `app/Main.cpp:2660` | path from toStdString() without the helper | `o.peaks = argValue (args, "--peaks").toStdString();` |
| `app/Main.cpp:2728` | path to narrow string: .string() | `juce::File (juce::String (model->absolutePath (amen).string())).loadFileAsData (st.bytes);` |
| `app/Main.cpp:2926` | path to narrow string: .string() | `juce::File file (juce::String ((out / name).string()));` |
| `app/Main.cpp:3822` | path from toStdString() without the helper | `o.database = argValue (args, "--db").toStdString();` |
| `app/Main.cpp:3823` | path from toStdString() without the helper | `o.peaks = argValue (args, "--peaks").toStdString();` |
| `app/Main.cpp:3893` | path to narrow string: .string() | `juce::File file (juce::String ((out / name).string()));` |
| `app/Main.cpp:3966` | path to narrow string: .string() | `const auto xpm = fileBytes (pack / (pack.filename().string() + ".xpm"));` |
| `app/Main.cpp:4284` | path from toStdString() without the helper | `: checkDatabase (argValue (args, "--check-database").toStdString()));` |
| `app/gui/AppModel.cpp:960` | path to narrow string: .string() | `if (n.iconSha && ! icons.empty()) t.customIcon = (icons / (*n.iconSha + ".png")).string();` |
| `app/gui/AppModel.cpp:2102` | path to narrow string: .string() | `+ report.safetyBackup->filename().string() + " (in the backups folder)."` |
| `app/gui/Evidence.cpp:93` | path to narrow string: .string() | `for (auto* suffix : { "", "-wal", "-shm" }) fs::remove (fs::path (file.string() + suffix), ec);` |
| `app/gui/Evidence.cpp:170` | path from toStdString() without the helper | `const fs::path desktop = juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getFullPathName().t` |
| `app/gui/Panels.cpp:1317` | path to narrow string: .string() | `return juce::String::fromUTF8 (l->name.c_str()) + "\n" + juce::String::fromUTF8 (l->root.string().c_str()) + "` |
| `app/gui/Panels.cpp:1362` | path to narrow string: .string() | `else if (r == 4) juce::File (juce::String::fromUTF8 (info->root.string().c_str())).revealToUser();` |
| `app/gui/Panels.cpp:1372` | path from toStdString() without the helper | `const auto c = model.relocateLibrary (id, dir.getFullPathName().toStdString(), false);` |
| `app/gui/Panels.cpp:1376` | path from toStdString() without the helper | `model.relocateLibrary (id, dir.getFullPathName().toStdString(), true);` |
| `app/gui/Panels.cpp:1636` | path to narrow string: .string() | `const auto image = juce::ImageCache::getFromFile (juce::File (juce::String::fromUTF8 ((model.iconFolder() / (m` |
| `app/gui/Settings.cpp:11` | path to narrow string: .string() | `props = std::make_unique<juce::PropertiesFile> (juce::File (juce::String (file.string())), o);` |
| `modules/sv_analysis/include/sv/analysis/ml_Spectral.h:65` | path joined with a std::string expression | `/** Soft harmonic mask H^2 / (H^2 + P^2 + 1e-30) of median-filtering HPSS (Fitzgerald 2010): H = median over` |
| `modules/sv_analysis/include/sv/analysis/ml_Spectral.h:69` | path joined with a std::string expression | `/** The percussive mask P^2 / (H^2 + P^2 + 1e-30) of the same separation (tempo/0.5.0). */` |
| `modules/sv_engine/src/ClipLoader.cpp:101` | path to narrow string: .string() | `c->timing.extension = job.file.has_extension() ? job.file.extension().string().substr (1) : std::string();` |
| `modules/sv_engine/src/ClipLoader.cpp:243` | path to narrow string: .string() | `log::warning ("audition: cannot load " + job.file.string() + ": " + error);` |
| `modules/sv_platform/src/PlatformPortable.cpp:198` | path from a narrow string | `v.name = pathToUtf8 (fs::path (label));` |
| `modules/sv_platform/src/PlatformPortable.cpp:199` | path from a narrow string | `v.fsType = pathToUtf8 (fs::path (fsName));` |
| `modules/sv_platform/src/PlatformPortable.cpp:232` | path from a narrow string | `v.name = bestMount == "/" ? "System" : pathToUtf8 (fs::path (bestMount).filename());` |
| `modules/sv_waveform/src/Service.cpp:52` | path to narrow string: .string() | `const auto aside = fs::path (opts.diskCache.string() + ".damaged");` |
| `modules/sv_waveform/src/Service.cpp:55` | path to narrow string: .string() | `fs::remove (fs::path (aside.string() + sfx), ec);` |
| `modules/sv_waveform/src/Service.cpp:56` | path to narrow string: .string() | `if (fs::exists (fs::path (opts.diskCache.string() + sfx), ec)) fs::rename (fs::path (opts.diskCache.string() +` |
| `tools/repro/legacy_fixture_85407a4.cpp:84` | path to narrow string: .string() | `std::printf ("legacy fixture written: %s\n", dbFile.string().c_str());` |
| `tools/svault/Synthetic.cpp:102` | path joined with a std::string expression | `writeWav16 (root / ("Pack " + std::to_string (pack + 1)) / k.folder / (name + ".wav"), render (g, k, dur (g), ` |
| `tools/svault/main.cpp:54` | path from a narrow string | `fs::path dbPath (const Args& a) { return a.flag ("db") ? fs::path (a.get ("db")) : platform::appDataFolder() /` |
| `tools/svault/main.cpp:55` | path from a narrow string | `fs::path peaksPath (const Args& a) { return a.flag ("db") ? fs::path (a.get ("db")).parent_path() / "peaks.sql` |
| `tools/svault/main.cpp:290` | path from a narrow string | `if (a.flag ("out")) { fs::create_directories (fs::path (a.get ("out")).parent_path()); std::ofstream (a.get ("` |
| `tools/svault/main.cpp:320` | path from a narrow string | `if (a.flag ("out")) { fs::create_directories (fs::path (a.get ("out")).parent_path()); std::ofstream (a.get ("` |

## Stream 1 or 2 (former B: organisation): 19 lines

| File:line | Kind | Code |
|---|---|---|
| `app/gui/Organisation.cpp:647` | path to narrow string: .string() | `if (info->icon && info->icon->kind == virt::IconRef::Kind::custom) pi.custom = (model.iconFolder() / (info->ic` |
| `app/gui/Organisation.cpp:1542` | path to narrow string: .string() | `u.image = juce::ImageCache::getFromFile (juce::File (juce::String::fromUTF8 ((model.iconFolder() / (u.sha + ".` |
| `app/gui/Organisation.cpp:1662` | path from toStdString() without the helper | `auto* d = IconImportDialog::show (*owner, self->model, self->node, fc.getResult().getFullPathName().toStdStrin` |
| `app/gui/Organisation.cpp:1857` | path to narrow string: .string() | `const auto image = juce::ImageCache::getFromFile (juce::File (juce::String::fromUTF8 ((model.iconFolder() / (i` |
| `app/gui/Organisation.cpp:1894` | path to narrow string: .string() | `const auto fileName = file.filename().string();` |
| `app/gui/Organisation.cpp:1996` | path to narrow string: .string() | `const auto fileName = utf8 (file.filename().string());` |
| `app/gui/Organisation.cpp:2610` | path to narrow string: .string() | `chooser = std::make_unique<juce::FileChooser> ("Save the restore report", juce::File (juce::String::fromUTF8 (` |
| `app/gui/Organisation.cpp:2617` | path to narrow string: .string() | `text << "Organisation backup check\n" << juce::String::fromUTF8 (self->file.filename().string().c_str()) << "\` |
| `app/gui/Organisation.cpp:2647` | path from toStdString() without the helper | `const std::filesystem::path chosen = fc.getResult().getFullPathName().toStdString();` |
| `app/gui/Organisation.cpp:2904` | path to narrow string: .string() | `g.drawText (utf8 (file.filename().string()), juce::Rectangle<float> (x0, b.getY() + 52 + 14, w, 26), juce::Jus` |
| `app/gui/Organisation.cpp:2918` | path to narrow string: .string() | `kv ("File", utf8 (file.filename().string()), y, t.colour (C::ink), true); y += 29;` |
| `app/gui/Organisation.cpp:3089` | path to narrow string: .string() | `else { info.customIcon = (model.iconFolder() / (node->icon->key + ".png")).string(); info.iconName = "Your PNG` |
| `app/gui/Organisation.cpp:3763` | path from a narrow string | `const auto file = std::filesystem::path (fc.getResult().getFullPathName().toStdString());` |
| `app/gui/Organisation.cpp:3778` | path from a narrow string | `auto collection = virt::readCollectionFile (std::filesystem::path (fc.getResult().getFullPathName().toStdStrin` |
| `modules/sv_virtual/src/Backup.cpp:262` | path to narrow string: .string() | `const fs::path temp = file.parent_path() / (file.filename().string() + ".tmp-" + newUuid());` |
| `modules/sv_virtual/src/Collection.cpp:368` | path to narrow string: .string() | `const fs::path temp = file.parent_path() / (file.filename().string() + ".tmp-" + newUuid());` |
| `modules/sv_virtual/src/Icons.cpp:60` | path joined with a std::string expression | `const fs::path target = iconFolder / (sha + ".png");` |
| `modules/sv_virtual/src/Icons.cpp:62` | path joined with a std::string expression | `const fs::path temp = iconFolder / (sha + ".png.tmp-" + newUuid());` |
| `modules/sv_virtual/src/SortKey.cpp:115` | path joined with a std::string expression | `// Smallest width w with 62^w > n, so the n keys i * 62^w / (n + 1) are distinct and non-zero.` |

## former C (editor, render): 5 lines

| File:line | Kind | Code |
|---|---|---|
| `modules/sv_dsp/src/DetMath.cpp:48` | path joined with a std::string expression | `const double s = (m - 1.0) / (m + 1.0), s2 = s * s;   // ln m = 2 atanh(s), \|s\| <= 0.1716` |
| `modules/sv_dsp/src/Onsets.cpp:144` | path joined with a std::string expression | `return energy (ps, i, i + w) / (before + floor);` |
| `modules/sv_editor/gui/EditorGui.cpp:895` | path joined with a std::string expression | `const int i = (int) (e.position.y / (rowHeight + 2.f));` |
| `modules/sv_editor/gui/EditorGui.cpp:920` | path joined with a std::string expression | `const int i = (int) (e.position.y / (rowHeight + 2.f));` |
| `modules/sv_render/src/Renderer.cpp:160` | path joined with a std::string expression | `result.file = outputDirectory / (stem + "." + settings.format);` |

## former D (analysis, models): 2 lines

| File:line | Kind | Code |
|---|---|---|
| `modules/sv_analysis/src/ml_Spectral.cpp:345` | path joined with a std::string expression | `mask[i] = h2 / (h2 + p2 + 1e-30);` |
| `modules/sv_analysis/src/ml_Spectral.cpp:358` | path joined with a std::string expression | `mask[i] = p2 / (h2 + p2 + 1e-30);` |

## former E (similarity): 13 lines

| File:line | Kind | Code |
|---|---|---|
| `app/gui/SimilaritySelfTest.cpp:98` | path to narrow string: .string() | `std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::FileOutputStream> (juce::File (juce::String (` |
| `app/gui/SimilaritySelfTest.cpp:111` | path to narrow string: .string() | `juce::File (juce::String (p.string())).loadFileAsData (b);` |
| `app/gui/SimilaritySelfTest.cpp:138` | path to narrow string: .string() | `if (e.is_regular_file()) before[e.path().string()] = fileHash (e.path());` |
| `app/gui/SimilaritySelfTest.cpp:178` | path to narrow string: .string() | `juce::File file (juce::String ((out / name).string()));` |
| `modules/sv_similarity/src/Hnsw.cpp:408` | path to narrow string: .string() | `return err ("io_error", "cannot write " + file.string());` |
| `modules/sv_similarity/src/Hnsw.cpp:416` | path to narrow string: .string() | `return err ("io_error", "cannot open " + file.string());` |
| `modules/sv_similarity/src/IndexFile.cpp:94` | path to narrow string: .string() | `return err ("io_error", "cannot write " + file.string());` |
| `modules/sv_similarity/src/IndexFile.cpp:103` | path to narrow string: .string() | `return err ("io_error", "cannot open " + file.string());` |
| `modules/sv_similarity/src/IvfFlat.cpp:284` | path to narrow string: .string() | `return err ("io_error", "cannot write " + file.string());` |
| `modules/sv_similarity/src/IvfFlat.cpp:293` | path to narrow string: .string() | `return err ("io_error", "cannot open " + file.string());` |
| `modules/sv_similarity/src/Numerics.h:24` | path joined with a std::string expression | `const double slope = (fp[j + 1] - fp[j]) / (xp[j + 1] - xp[j]);` |
| `modules/sv_similarity/src/VectorStore.cpp:298` | path to narrow string: .string() | `if (error) *error = "cannot write " + file.string();` |
| `modules/sv_similarity/src/VectorStore.cpp:309` | path to narrow string: .string() | `return fail ("cannot open " + file.string());` |

## Lead (sv_db): 1 lines

| File:line | Kind | Code |
|---|---|---|
| `modules/sv_db/src/Migrations.cpp:75` | path to narrow string: .string() | `auto name = db.path().stem().string() + "-v" + std::to_string (r.fromVersion) + "-" + nowIso() + ".sqlite";` |

