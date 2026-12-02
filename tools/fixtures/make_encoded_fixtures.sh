#!/bin/sh
# Regenerates tests/fixtures/encoded/: a 0.5 s, 440 Hz sine at -6.02 dBFS (amplitude 0.5), 44.1 kHz stereo,
# in every compressed or non-WAV container the decoder tests cover. Generated content only (no third-party
# audio). WAV fixtures are written by the tests themselves.
set -e
out="$(dirname "$0")/../../tests/fixtures/encoded"
mkdir -p "$out"
src="aevalsrc=0.5*sin(2*PI*440*t):s=44100:d=0.5"
gen() { ffmpeg -hide_banner -loglevel error -y -f lavfi -i "$src" -filter_complex "[0]pan=stereo|c0=c0|c1=c0" -map_metadata -1 -fflags +bitexact "$@"; }
gen -c:a flac -sample_fmt s16 "$out/tone440.flac"
gen -c:a libmp3lame -b:a 128k "$out/tone440.mp3"
gen -c:a libvorbis -q:a 4 "$out/tone440.ogg"
gen -c:a pcm_s16be "$out/tone440.aiff"
gen -c:a aac -b:a 128k "$out/tone440_aac.m4a"
gen -c:a alac -sample_fmt s16p "$out/tone440_alac.m4a"
gen -c:a pcm_s24le "$out/tone440.caf"
ffmpeg -version | head -1 > "$out/GENERATOR.txt"
