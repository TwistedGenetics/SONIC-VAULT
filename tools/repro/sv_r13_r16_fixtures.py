# Reproduction fixtures for SV-R13 (tracks classified as instruments), SV-R14 (a 61-minute
# recording rejected as unsupported) and SV-R16 (a normalised sub counted as clipped). Generated sine
# tones only; the file and folder names follow the owner's report, the folder names are assumed.
# usage: python3 -I sv_r13_r16_fixtures.py OUTDIR
import math, struct, sys, wave, os
root = sys.argv[1]
def write(path, freq, seconds, rate, amp=0.3, full_scale=False):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    n = int(seconds * rate)
    with wave.open(path, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
        frames = bytearray()
        for i in range(n):
            v = math.sin(2 * math.pi * freq * i / rate)
            s = int(round(v * 32767)) if full_scale else int(round(v * amp * 32767))
            frames += struct.pack('<h', max(-32768, min(32767, s)))
        w.writeframes(bytes(frames))
write(f"{root}/Jungle/Big Vern - Big Bass EP/Big Vern - Big Bass.wav", 110, 330, 8000)
write(f"{root}/Hard and Pure - Jungle Fever EP/Hard and Pure - Jungle Fever.wav", 220, 360, 8000)
write(f"{root}/Tango/Future Followers EP (1995)/02 Tango - Future Followers.wav", 330, 410, 8000)
write(f"{root}/Vinyl Rips/One_A_One_Sound_-_The_Tip_Off.wav", 165, 300, 8000)
write(f"{root}/Bass/Sub_40Hz_Normalised.wav", 40, 1.0, 44100, full_scale=True)
write(f"{root}/Field/Field recording 61 min.wav", 50, 3660, 1000)
