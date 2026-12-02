# Reproduction fixtures for round 4 (SV-R13 reopened, SV-R14, SV-R16, SV-R20): generated sine tones
# under the release names from the owner's report. Folder names are assumed (release folders with
# "EP", "Vinyl" and similar). A truncated MP3 copy and an MP3 inside a .wav stand in for unreadable
# files. No third-party audio.
# usage: python3 -I round4_fixtures.py OUTDIR [ENCODED_FIXTURES_DIR]
import math, os, struct, sys, wave
root = sys.argv[1]
enc = sys.argv[2] if len(sys.argv) > 2 else None
def write(rel, freq, seconds, rate=4000):
    path = os.path.join(root, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    n = int(seconds * rate)
    with wave.open(path, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
        w.writeframes(b''.join(struct.pack('<h', int(round(0.3 * 32767 * math.sin(2 * math.pi * freq * i / rate)))) for i in range(n)))
tracks = [
    ("Reference/Nachtbraker - Woke EP/Nachtbraker - Woke.wav", 307.25),
    ("Reference/Randall - II Worlds EP/Randall - II Worlds.wav", 330),
    ("Reference/Tango/Future Followers EP (1995)/02 Tango - Future Followers.wav", 410),
    ("Reference/Wild Rythems - The Realm (Vinyl)/Wild Rythems - The Realm.wav", 300),
    ("Reference/DJ Nut Nut/DJ Nut Nut - Special Dedication.wav", 320),
    ("Reference/Bass Patrol/Bass Patrol - Where the Freak At.wav", 290),
    ("Reference/Boymerang/Boymerang - Soul Beat Runna.wav", 380),
    ("Samples/Bass/Reese/Dark_Reese_Bass_F#_174.wav", 1.0),
    ("Samples/Keys/Rhodes_EP_C3.wav", 2.0),
    ("Samples/Drums/Kicks/Kick_Punchy_01.wav", 0.3),
]
for i, (rel, sec) in enumerate(tracks):
    write(rel, 110 + 20 * i, sec)
if enc:
    mp3 = open(os.path.join(enc, 'tone440.mp3'), 'rb').read()
    os.makedirs(os.path.join(root, 'Reference/Broken'), exist_ok=True)
    open(os.path.join(root, 'Reference/Broken/Artist - Mixtape Side A.wav'), 'wb').write(mp3)       # MP3 bytes in a .wav
    open(os.path.join(root, 'Reference/Broken/Artist - Cut Short.mp3'), 'wb').write(mp3[:len(mp3) // 40])
