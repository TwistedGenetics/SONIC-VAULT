# SV-R42 reproduction (round 10): what the earlier library walk found, and what it said, compared
# with this build's, on a generated multi-depth library. No third-party audio, no owner data.
#
# usage: python3 -I sv_r42_discovery_repro.py SVAULT_OLD SVAULT_NEW WORKDIR
#   SVAULT_OLD  svault built from the owner's build (8a1adc45b0ef) or any earlier one
#   SVAULT_NEW  svault built from this branch
#   WORKDIR     an empty folder; put it on an external volume to repeat the test there
#
# Scenarios (each starts from a new database and a full first scan, then an incremental rescan, as
# the owner's library had):
#   A. Every folder readable: the files only the new walk can see (no extension, linked folder).
#   B. A folder without permission (run as another user when this runs as root; skipped on Windows):
#      the old walk skipped it without a word; the new walk reports it.
#   C. A folder that cannot be opened with an error other than "permission denied" (EPERM, EIO,
#      EMFILE, ...). Made here by lowering the process's open-file limit to 12 (POSIX only): the old
#      walk kept one folder open per level, so opening a deeper folder failed with "Too many open
#      files". The old walk stopped there, in every scan, wrote one log line and reported the scan
#      as finished: a few files, 0 new, 0 failed. The new walk keeps one folder open at a time and
#      records any folder it cannot open. This shows the mechanism; which error the owner's drive
#      gives is in the owner's next report (Library Health > Folder walk).
import json, math, os, shutil, sqlite3, struct, subprocess, sys, wave
try:
    import resource
except ImportError:
    resource = None

old, new, work = sys.argv[1], sys.argv[2], os.path.abspath(sys.argv[3])

def tone(seconds=0.2, rate=8000, freq=220.0):
    return b''.join(struct.pack('<h', int(round(0.3 * 32767 * math.sin(2 * math.pi * freq * i / rate)))) for i in range(int(seconds * rate)))

def write_wav(path, seconds=0.2):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(8000); w.writeframes(tone(seconds))

def write_aiff(path, seconds=0.2):
    # A minimal AIFF (big-endian PCM), written by hand: classic Mac files often have no extension.
    os.makedirs(os.path.dirname(path), exist_ok=True)
    le = tone(seconds)
    be = b''.join(le[i + 1:i + 2] + le[i:i + 1] for i in range(0, len(le), 2))
    frames = len(be) // 2
    rate80 = bytes.fromhex('400BFA00000000000000')            # 8000 Hz as an 80-bit extended float
    comm = b'COMM' + struct.pack('>I', 18) + struct.pack('>hIh', 1, frames, 16) + rate80
    ssnd = b'SSND' + struct.pack('>I', 8 + len(be)) + struct.pack('>II', 0, 0) + be
    body = b'AIFF' + comm + ssnd
    with open(path, 'wb') as f: f.write(b'FORM' + struct.pack('>I', len(body)) + body)

def make_library(root, elsewhere, locked=False):
    expect_all = []
    def wav(rel): write_wav(os.path.join(root, rel)); expect_all.append(rel)
    for rel in ['01 Top_Kick.wav', '02 Top_Snare.WAV', '03 Top_Hat.wav',
                'Packs/Pack A/Drums/Kicks/Kick_01.wav', 'Packs/Pack A/Drums/Kicks/Deep/Kick_Deep_01.wav',
                'Packs/Pack A/Drums/Snares/Snare_01.wav', 'Packs/Pack B/Bass/Reese/Reese_F#_174.wav',
                'Breaks/170/Amen_170.wav']:
        wav(rel)
    write_aiff(os.path.join(root, 'Old CD/Amen Break')); expect_all.append('Old CD/Amen Break')
    write_aiff(os.path.join(root, 'Old CD/Think Break')); expect_all.append('Old CD/Think Break')
    write_aiff(os.path.join(root, 'Old CD/Funky Drummer')); expect_all.append('Old CD/Funky Drummer')
    write_wav(os.path.join(root, '.Trashes/old.wav'))           # hidden: left out on purpose
    with open(os.path.join(root, 'Breaks/Amen_170.wav.asd'), 'w') as f: f.write('ableton analysis')
    write_wav(os.path.join(elsewhere, 'Shared Breaks/Apache.wav'))
    write_wav(os.path.join(elsewhere, 'Shared Breaks/Deep/Hot Pants.wav'))
    if os.name != 'nt':
        os.symlink(os.path.join(elsewhere, 'Shared Breaks'), os.path.join(root, 'Linked Breaks'), target_is_directory=True)
        expect_all += ['Linked Breaks/Apache.wav', 'Linked Breaks/Deep/Hot Pants.wav']
    if locked:
        write_wav(os.path.join(root, 'Locked Pack/Locked_Loop.wav'))
        os.chmod(os.path.join(root, 'Locked Pack'), 0)
    return expect_all

def run(svault, db, args, user=None, nofile=None):
    cmd = [svault, '--db', db] + args
    if user: cmd = ['runuser', '-u', user, '--'] + cmd
    pre = (lambda: resource.setrlimit(resource.RLIMIT_NOFILE, (nofile, nofile))) if nofile else None
    p = subprocess.run(cmd, capture_output=True, text=True, preexec_fn=pre)
    return p.returncode, (p.stdout + p.stderr)

def counts(db):
    d = sqlite3.connect(db)
    r = {'indexed': d.execute("SELECT count(*) FROM sample_files WHERE status <> 'missing'").fetchone()[0],
         'missing': d.execute("SELECT count(*) FROM sample_files WHERE status = 'missing'").fetchone()[0]}
    cols = [c[1] for c in d.execute('PRAGMA table_info(scan_jobs)')]
    if 'discovery_json' in cols:
        j = d.execute('SELECT discovery_json FROM scan_jobs WHERE discovery_json IS NOT NULL ORDER BY id DESC LIMIT 1').fetchone()
        if j:
            j = json.loads(j[0])
            r['walk'] = {k: j[k] for k in ('complete', 'directories_visited', 'directories_unreadable', 'files', 'audio_candidates', 'recognised_by_content', 'folder_links_followed')}
            r['walk']['excluded'] = j['excluded']
            r['walk']['access_errors'] = [{'code': e['code'], 'message': e['message']} for e in j['access_errors']]
    d.close()
    return r

def last_line(out):
    lines = [l for l in out.replace('\r', '\n').split('\n') if l.strip()]
    keep = [l.strip() for l in lines if 'finished' in l or l.startswith('warning') or 'stopped early' in l]
    return keep[-3:] if keep else lines[-1:]

results = {}
as_root = hasattr(os, 'geteuid') and os.geteuid() == 0
for scenario in ('A', 'B', 'C'):
    if scenario in ('B', 'C') and (os.name == 'nt' or resource is None): continue
    base = os.path.join(work, scenario)
    shutil.rmtree(base, ignore_errors=True)
    root, elsewhere = os.path.join(base, 'External SSD', 'Samples'), os.path.join(base, 'Elsewhere')
    os.makedirs(root)
    expect = make_library(root, elsewhere, locked=(scenario == 'B'))
    user = 'nobody' if (scenario == 'B' and as_root) else None
    if user:
        subprocess.run(['chown', '-R', user, base]); os.chmod(base, 0o755)
        os.chmod(os.path.join(root, 'Locked Pack'), 0)
    results[scenario] = {'expected_visible_audio': len(expect), 'open_file_limit': 12 if scenario == 'C' else 'unchanged', 'run_as': user or 'this user'}
    for label, sv in (('old', old), ('new', new)):
        db = os.path.join(base, label + '.sqlite')
        if user: open(db, 'a').close(); subprocess.run(['chown', user, db]); subprocess.run(['chown', user, base])
        rc, out = run(sv, db, ['add-library', root, '--name', 'Samples SSD'], user)
        if rc != 0: raise SystemExit(label + ': add-library failed: ' + out)
        nofile = 12 if scenario == 'C' else None
        rc1, out1 = run(sv, db, ['scan', '--threads', '2'], user, nofile)
        rc2, out2 = run(sv, db, ['scan', '--threads', '2'], user, nofile)
        results[scenario][label] = {'first_scan': last_line(out1), 'rescan': last_line(out2), 'exit': [rc1, rc2], **counts(db)}
    if scenario == 'B': os.chmod(os.path.join(root, 'Locked Pack'), 0o755)

print(json.dumps(results, indent=2))
