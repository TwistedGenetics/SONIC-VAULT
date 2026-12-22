# Your library, first open, and going back

For SONIC-VAULT 0.2.0 Integrated Beta Test 1. Section 5 says what each statement was checked against (the code or a test at integration head
`e392b525`, and the backup check at the merge of 22 December), what was taken from other records, and what could not be checked.

## In short

- Your audio files are never changed. This build only reads them.
- The first time it opens, the build upgrades your library database from schema 7 to schema 14. It saves a backup
  first.
- After that, the Phase 1 build will not open the upgraded database. It says so and changes nothing.
- To go back, you put the old database back. The steps are below.

## 1. Before you install: keep a copy (2 minutes)

1. Quit SONIC-VAULT.
2. In Finder choose **Go › Go to Folder…**, type `~/Library/Application Support/SONIC-VAULT` and press Return.
3. Copy that whole folder somewhere safe, for example to your Desktop. It holds `library.sqlite` (your library
   database), your settings, the log and your custom icons.
4. Keep your Phase 1 disk image.

This copy is your simplest way back. The build also makes its own backup (next section), but your copy has
everything in one place.

## 2. What happens on first open

1. The build opens `library.sqlite` and sees schema 7.
2. It writes a backup into the `backups` folder beside the database:
   `backups/library-v7-<date>T<time>Z.sqlite`. The time is UTC, and the colons in it are written as hyphens.
   It then opens that backup and checks it. If the backup cannot be written or does not pass the check, the
   upgrade stops, your library stays at schema 7, and the build tells you.
3. It applies the upgrades 8 to 14 as one step. If any part fails, none of them is kept: the database stays at
   schema 7, and the build tells you it could not open the library.
4. **Help › About This Build** then reads "Database schema: 14".

What the upgrade adds: tables and columns for folders and collections, the sample editor, suggestions, similar
sounds and export. Nothing already in your library is removed.

Nothing in your existing library is measured again on first open. New work starts only when you ask for it
(for example **Library › Measure Suggestions**).

## 3. Going back to the Phase 1 build

The Phase 1 build refuses a schema 14 database with the message that the database is "newer than this build",
and changes nothing. So put the old database back first.

**The simple way (your copy from section 1):**

1. Quit SONIC-VAULT.
2. In Finder, go to `~/Library/Application Support/`.
3. Rename the folder `SONIC-VAULT` to `SONIC-VAULT beta` (keep it until you are sure).
4. Copy your saved folder back there, named `SONIC-VAULT`.
5. Open the Phase 1 build.

**If you have no copy (the build's own backup):**

1. Quit SONIC-VAULT.
2. Go to `~/Library/Application Support/SONIC-VAULT`.
3. Move these files out of the folder, for example to your Desktop: `library.sqlite`, and `library.sqlite-wal`
   and `library.sqlite-shm` if they are there. Move all of them: the last two belong to the upgraded database
   and must not stay beside the old one.
4. Copy `backups/library-v7-….sqlite` into the folder and rename the copy `library.sqlite`.
5. Open the Phase 1 build.

Either way, anything you did in the beta (folders, collections, edits, slices) stays in the database you moved
aside, not in the one you went back to. Your audio files are the same in both.

## 4. If anything looks wrong

- **The build says the backup "could not be verified", or that the backup failed.** Nothing was changed. A full
  disk is one cause: free some space and open the build again. If it happens twice, send the message and the log.
- **The build says it could not open its library database.** Do not delete anything. Quit, and send the
  message and the log (**Help › Show App Data Folder**, `sonic-vault.log`). Your schema 7 backup and your own
  copy are untouched.
- **Samples seem to be missing.** Check in Finder that the files are where they were. The build never moves or
  deletes audio files. Then send the log.
- **You want to stop testing.** Go back as in section 3. Nothing needs to be uninstalled first.
- The log holds file paths from your library. Look through it before you send it.

## 5. What was checked, and what was not

| Statement | Checked against |
|---|---|
| A backup is written before any upgrade, named `<database name>-v<old schema>-<UTC time>.sqlite` in `backups` beside the database, colons as hyphens | `modules/sv_db/src/Migrations.cpp` (the backup is made before the first upgrade statement); `tests/unit/test_upgrade.cpp` checks the `-v7-` name |
| The backup is opened and checked (schema version and SQLite's integrity check) before anything is upgraded; a backup that fails is removed and the upgrade stops | `Migrations.cpp` (ADR-0034); "Migration safety" tests in `tests/unit/test_upgrade.cpp`: stopped inside each upgrade 8 to 14, disk full, device errors at every write, read-only. Run on Linux only when this was written |
| The upgrades are applied as one step, and a failure keeps none of them | `Migrations.cpp`: one transaction around all pending upgrades; the upgrade tests in `tests/unit/test_upgrade.cpp` |
| A build refuses a database newer than itself, "refusing to open it so no data is lost" | `Migrations.cpp`. That the released Phase 1 build has this same check is taken from the lead's record (`docs/parallel/BETA-0.2.0-TEST-1.md`, section 1), not re-tested by Stream 3 |
| The database has `-wal` and `-shm` files beside it while in use | `modules/sv_db/src/Database.cpp` sets WAL mode |
| Nothing already in the library is removed by the upgrade; nothing is measured again on first open | Taken from the lead's testing guide (`docs/parallel/TESTING-THE-INTEGRATED-BUILD.md`, sections 1 and 7a) and Stream 1's upgrade tests; not re-checked by Stream 3 |
| The app tells you when it cannot open the database | `app/Main.cpp` ("SONIC-VAULT could not open its library database") |

**Not checked by Stream 3:**
- The upgrade on your real library. It was run only on test libraries, in the cloud workspace and in CI.
- The restore steps of section 3 on a Mac. They follow from how the files are named and used; nobody has walked
  through them on your machine.
- How long the upgrade takes on a large library.
