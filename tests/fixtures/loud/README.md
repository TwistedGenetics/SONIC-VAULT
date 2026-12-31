# A very loud Vorbis file

`quiet_then_loud.ogg`: a 220 Hz sine, amplitude 0.2 for 3 s, then 5.2 (+14 dB over full scale) for 1 s; 44.1 kHz, mono. Generated, no third-party audio (D-77):

    ffmpeg -f lavfi -i "aevalsrc=0.2*sin(2*PI*220*t)+if(gt(t\,3)\,5*sin(2*PI*220*t)\,0):s=44100:d=4" -f f32le - |
    ffmpeg -f f32le -ar 44100 -ac 1 -i - -c:a libvorbis -q:a 3 -fflags +bitexact quiet_then_loud.ogg
