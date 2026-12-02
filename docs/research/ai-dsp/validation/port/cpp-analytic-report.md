<!-- Output of build/local/tests/sv_ai_dsp_report at ed37133 (clean tree; C++ as at 51361ac), Linux sandbox, GCC RelWithDebInfo; exit status 1 (two gating FAILs: CPP-KEY3-SINGLE-reese-29-5saws-20c, restored, and CPP-KEY4-SINGLE-reese-29-5saws-20c, the same F-D12 case in key/0.4.0). -->
# C++ DSP port validation (defaults tempo/0.4.0, key/0.3.0, octave-check/0.2.0, root-note/0.3.0; selectable tempo/0.4.1, key/0.4.0, root-note/0.4.0, written-compare/0.2.0)

Analytic references: fixture parameters (tests/streams/ai-dsp/Synth.h). Synthetic material only; not an accuracy claim.

| ID | Quantity | Reference | Measured | Tolerance | Status |
|---|---|---|---|---|---|
| CPP-TEMPO-LOOP-96-four_floor-2bar-44100 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-four_floor-4bar-44100 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-two_step-2bar-44100 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-two_step-4bar-44100 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-break-2bar-44100 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-break-4bar-44100 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-half_time-2bar-44100 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-half_time-4bar-44100 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-four_floor-2bar-44100 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-four_floor-4bar-44100 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-two_step-2bar-44100 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-two_step-4bar-44100 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-break-2bar-44100 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-break-4bar-44100 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-half_time-2bar-44100 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-half_time-4bar-44100 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-four_floor-2bar-44100 | BPM of a trimmed loop | 140.00 | 140.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-four_floor-4bar-44100 | BPM of a trimmed loop | 140.00 | 140.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-two_step-2bar-44100 | BPM of a trimmed loop | 140.00 | 140.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-two_step-4bar-44100 | BPM of a trimmed loop | 140.00 | 140.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-break-2bar-44100 | BPM of a trimmed loop | 140.00 | 140.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-break-4bar-44100 | BPM of a trimmed loop | 140.00 | 140.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-half_time-2bar-44100 | BPM of a trimmed loop | 140.00 | 140.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-half_time-4bar-44100 | BPM of a trimmed loop | 140.00 | 140.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-four_floor-2bar-44100 | BPM of a trimmed loop | 170.00 | 169.9995 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-four_floor-4bar-44100 | BPM of a trimmed loop | 170.00 | 170.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-two_step-2bar-44100 | BPM of a trimmed loop | 170.00 | 169.9995 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-two_step-4bar-44100 | BPM of a trimmed loop | 170.00 | 170.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-break-2bar-44100 | BPM of a trimmed loop | 170.00 | 169.9995 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-break-4bar-44100 | BPM of a trimmed loop | 170.00 | 170.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-half_time-2bar-44100 | BPM of a trimmed loop | 170.00 | 169.9995 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-half_time-4bar-44100 | BPM of a trimmed loop | 170.00 | 170.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-four_floor-2bar-44100 | BPM of a trimmed loop | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-four_floor-4bar-44100 | BPM of a trimmed loop | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-two_step-2bar-44100 | BPM of a trimmed loop | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-two_step-4bar-44100 | BPM of a trimmed loop | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-break-2bar-44100 | BPM of a trimmed loop | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-break-4bar-44100 | BPM of a trimmed loop | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-half_time-2bar-44100 | BPM of a trimmed loop | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-half_time-4bar-44100 | BPM of a trimmed loop | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-four_floor-2bar-48000 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-four_floor-4bar-48000 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-two_step-2bar-48000 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-two_step-4bar-48000 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-break-2bar-48000 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-break-4bar-48000 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-half_time-2bar-48000 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-96-half_time-4bar-48000 | BPM of a trimmed loop | 96.00 | 96.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-four_floor-2bar-48000 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-four_floor-4bar-48000 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-two_step-2bar-48000 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-two_step-4bar-48000 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-break-2bar-48000 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-break-4bar-48000 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-half_time-2bar-48000 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-128-half_time-4bar-48000 | BPM of a trimmed loop | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-four_floor-2bar-48000 | BPM of a trimmed loop | 140.00 | 140.0004 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-four_floor-4bar-48000 | BPM of a trimmed loop | 140.00 | 139.9999 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-two_step-2bar-48000 | BPM of a trimmed loop | 140.00 | 140.0004 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-two_step-4bar-48000 | BPM of a trimmed loop | 140.00 | 139.9999 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-break-2bar-48000 | BPM of a trimmed loop | 140.00 | 140.0004 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-break-4bar-48000 | BPM of a trimmed loop | 140.00 | 139.9999 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-half_time-2bar-48000 | BPM of a trimmed loop | 140.00 | 140.0004 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-140-half_time-4bar-48000 | BPM of a trimmed loop | 140.00 | 139.9999 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-four_floor-2bar-48000 | BPM of a trimmed loop | 170.00 | 170.0005 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-four_floor-4bar-48000 | BPM of a trimmed loop | 170.00 | 169.9999 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-two_step-2bar-48000 | BPM of a trimmed loop | 170.00 | 170.0005 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-two_step-4bar-48000 | BPM of a trimmed loop | 170.00 | 169.9999 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-break-2bar-48000 | BPM of a trimmed loop | 170.00 | 170.0005 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-break-4bar-48000 | BPM of a trimmed loop | 170.00 | 169.9999 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-half_time-2bar-48000 | BPM of a trimmed loop | 170.00 | 170.0005 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-170-half_time-4bar-48000 | BPM of a trimmed loop | 170.00 | 169.9999 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-four_floor-2bar-48000 | BPM of a trimmed loop | 174.00 | 173.9997 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-four_floor-4bar-48000 | BPM of a trimmed loop | 174.00 | 173.9997 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-two_step-2bar-48000 | BPM of a trimmed loop | 174.00 | 173.9997 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-two_step-4bar-48000 | BPM of a trimmed loop | 174.00 | 173.9997 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-break-2bar-48000 | BPM of a trimmed loop | 174.00 | 173.9997 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-break-4bar-48000 | BPM of a trimmed loop | 174.00 | 173.9997 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-half_time-2bar-48000 | BPM of a trimmed loop | 174.00 | 173.9997 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-LOOP-174-half_time-4bar-48000 | BPM of a trimmed loop | 174.00 | 173.9997 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO-EXCERPT-100-two_step | BPM of a swung 4.6 s excerpt | 100.00 | 100.0026 | Accuracy 1 (4 %), not snapped | PASS |
| CPP-TEMPO-EXCERPT-100-break | BPM of a swung 4.6 s excerpt | 100.00 | 99.9749 | Accuracy 1 (4 %), not snapped | PASS |
| CPP-TEMPO-EXCERPT-140-two_step | BPM of a swung 4.6 s excerpt | 140.00 | 139.9943 | Accuracy 1 (4 %), not snapped | PASS |
| CPP-TEMPO-EXCERPT-140-break | BPM of a swung 4.6 s excerpt | 140.00 | 139.9980 | Accuracy 1 (4 %), not snapped | PASS |
| CPP-TEMPO-EXCERPT-172-two_step | BPM of a swung 4.6 s excerpt | 172.00 | 171.9158 | Accuracy 1 (4 %), not snapped | PASS |
| CPP-TEMPO-EXCERPT-172-break | BPM of a swung 4.6 s excerpt | 172.00 | 171.9242 | Accuracy 1 (4 %), not snapped | PASS |
| CPP-TEMPO31-HT2-p4-160-44100 | BPM of a 2-bar half-time loop (off-beat kicks) | 160.00 | 160.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p4-160-48000 | BPM of a 2-bar half-time loop (off-beat kicks) | 160.00 | 160.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p4-165-44100 | BPM of a 2-bar half-time loop (off-beat kicks) | 165.00 | 164.9999 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p4-165-48000 | BPM of a 2-bar half-time loop (off-beat kicks) | 165.00 | 165.0004 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p4-170-44100 | BPM of a 2-bar half-time loop (off-beat kicks) | 170.00 | 169.9995 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p4-170-48000 | BPM of a 2-bar half-time loop (off-beat kicks) | 170.00 | 170.0005 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p4-174-44100 | BPM of a 2-bar half-time loop (off-beat kicks) | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p4-174-48000 | BPM of a 2-bar half-time loop (off-beat kicks) | 174.00 | 173.9997 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p5-160-44100 | BPM of a 2-bar half-time loop (off-beat kicks) | 160.00 | 160.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p5-160-48000 | BPM of a 2-bar half-time loop (off-beat kicks) | 160.00 | 160.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p5-165-44100 | BPM of a 2-bar half-time loop (off-beat kicks) | 165.00 | 164.9999 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p5-165-48000 | BPM of a 2-bar half-time loop (off-beat kicks) | 165.00 | 165.0004 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p5-170-44100 | BPM of a 2-bar half-time loop (off-beat kicks) | 170.00 | 169.9995 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p5-170-48000 | BPM of a 2-bar half-time loop (off-beat kicks) | 170.00 | 170.0005 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p5-174-44100 | BPM of a 2-bar half-time loop (off-beat kicks) | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO31-HT2-p5-174-48000 | BPM of a 2-bar half-time loop (off-beat kicks) | 174.00 | 173.9997 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO40-RANDOMHITS-0 | the sparse-loop test does not accept random hits | not a sparse loop | gate not_rhythmic | sparseLoop false | PASS |
| CPP-TEMPO40-RANDOMHITS-1 | the sparse-loop test does not accept random hits | not a sparse loop | gate not_rhythmic | sparseLoop false | PASS |
| CPP-TEMPO40-RANDOMHITS-2 | the sparse-loop test does not accept random hits | not a sparse loop | gate not_rhythmic | sparseLoop false | PASS |
| CPP-TEMPO40-RANDOMHITS-3 | the sparse-loop test does not accept random hits | not a sparse loop | gate not_rhythmic | sparseLoop false | PASS |
| CPP-TEMPO40-RANDOMHITS-4 | the sparse-loop test does not accept random hits | not a sparse loop | gate not_rhythmic | sparseLoop false | PASS |
| CPP-TEMPO40-RANDOMHITS-5 | the sparse-loop test does not accept random hits | not a sparse loop | gate not_rhythmic | sparseLoop false | PASS |
| CPP-TEMPO40-RANDOMHITS-6 | the sparse-loop test does not accept random hits | not a sparse loop | gate not_rhythmic | sparseLoop false | PASS |
| CPP-TEMPO40-RANDOMHITS-7 | the sparse-loop test does not accept random hits | not a sparse loop | gate not_rhythmic | sparseLoop false | PASS |
| CPP-TEMPO40-RANDOMHITS-8 | the sparse-loop test does not accept random hits | not a sparse loop | gate not_rhythmic | sparseLoop false | PASS |
| CPP-TEMPO40-RANDOMHITS-9 | the sparse-loop test does not accept random hits | not a sparse loop | gate not_rhythmic | sparseLoop false | PASS |
| CPP-TEMPO-GATE-noise | gate | not ok | not_rhythmic | any gate except ok | PASS |
| CPP-TEMPO-GATE-silence | gate | silent | silent | exact | PASS |
| CPP-KEY-C-major-saw-44100 | key of an I-IV-V-I progression | C major | C major | exact | PASS |
| CPP-KEY-C-major-square-48000 | key of an I-IV-V-I progression | C major | C major | exact | PASS |
| CPP-KEY-C-minor-saw-44100 | key of an I-IV-V-I progression | C minor | C minor | exact | PASS |
| CPP-KEY-C-minor-square-48000 | key of an I-IV-V-I progression | C minor | C minor | exact | PASS |
| CPP-KEY-C#-major-saw-44100 | key of an I-IV-V-I progression | C# major | C# major | exact | PASS |
| CPP-KEY-C#-major-square-48000 | key of an I-IV-V-I progression | C# major | C# major | exact | PASS |
| CPP-KEY-C#-minor-saw-44100 | key of an I-IV-V-I progression | C# minor | C# minor | exact | PASS |
| CPP-KEY-C#-minor-square-48000 | key of an I-IV-V-I progression | C# minor | C# minor | exact | PASS |
| CPP-KEY-D-major-saw-44100 | key of an I-IV-V-I progression | D major | D major | exact | PASS |
| CPP-KEY-D-major-square-48000 | key of an I-IV-V-I progression | D major | D major | exact | PASS |
| CPP-KEY-D-minor-saw-44100 | key of an I-IV-V-I progression | D minor | D minor | exact | PASS |
| CPP-KEY-D-minor-square-48000 | key of an I-IV-V-I progression | D minor | D minor | exact | PASS |
| CPP-KEY-D#-major-saw-44100 | key of an I-IV-V-I progression | D# major | D# major | exact | PASS |
| CPP-KEY-D#-major-square-48000 | key of an I-IV-V-I progression | D# major | D# major | exact | PASS |
| CPP-KEY-D#-minor-saw-44100 | key of an I-IV-V-I progression | D# minor | D# minor | exact | PASS |
| CPP-KEY-D#-minor-square-48000 | key of an I-IV-V-I progression | D# minor | D# minor | exact | PASS |
| CPP-KEY-E-major-saw-44100 | key of an I-IV-V-I progression | E major | E major | exact | PASS |
| CPP-KEY-E-major-square-48000 | key of an I-IV-V-I progression | E major | E major | exact | PASS |
| CPP-KEY-E-minor-saw-44100 | key of an I-IV-V-I progression | E minor | E minor | exact | PASS |
| CPP-KEY-E-minor-square-48000 | key of an I-IV-V-I progression | E minor | E minor | exact | PASS |
| CPP-KEY-F-major-saw-44100 | key of an I-IV-V-I progression | F major | F major | exact | PASS |
| CPP-KEY-F-major-square-48000 | key of an I-IV-V-I progression | F major | F major | exact | PASS |
| CPP-KEY-F-minor-saw-44100 | key of an I-IV-V-I progression | F minor | F minor | exact | PASS |
| CPP-KEY-F-minor-square-48000 | key of an I-IV-V-I progression | F minor | F minor | exact | PASS |
| CPP-KEY-F#-major-saw-44100 | key of an I-IV-V-I progression | F# major | F# major | exact | PASS |
| CPP-KEY-F#-major-square-48000 | key of an I-IV-V-I progression | F# major | F# major | exact | PASS |
| CPP-KEY-F#-minor-saw-44100 | key of an I-IV-V-I progression | F# minor | F# minor | exact | PASS |
| CPP-KEY-F#-minor-square-48000 | key of an I-IV-V-I progression | F# minor | F# minor | exact | PASS |
| CPP-KEY-G-major-saw-44100 | key of an I-IV-V-I progression | G major | G major | exact | PASS |
| CPP-KEY-G-major-square-48000 | key of an I-IV-V-I progression | G major | G major | exact | PASS |
| CPP-KEY-G-minor-saw-44100 | key of an I-IV-V-I progression | G minor | G minor | exact | PASS |
| CPP-KEY-G-minor-square-48000 | key of an I-IV-V-I progression | G minor | G minor | exact | PASS |
| CPP-KEY-G#-major-saw-44100 | key of an I-IV-V-I progression | G# major | G# major | exact | PASS |
| CPP-KEY-G#-major-square-48000 | key of an I-IV-V-I progression | G# major | G# major | exact | PASS |
| CPP-KEY-G#-minor-saw-44100 | key of an I-IV-V-I progression | G# minor | G# minor | exact | PASS |
| CPP-KEY-G#-minor-square-48000 | key of an I-IV-V-I progression | G# minor | G# minor | exact | PASS |
| CPP-KEY-A-major-saw-44100 | key of an I-IV-V-I progression | A major | A major | exact | PASS |
| CPP-KEY-A-major-square-48000 | key of an I-IV-V-I progression | A major | A major | exact | PASS |
| CPP-KEY-A-minor-saw-44100 | key of an I-IV-V-I progression | A minor | A minor | exact | PASS |
| CPP-KEY-A-minor-square-48000 | key of an I-IV-V-I progression | A minor | A minor | exact | PASS |
| CPP-KEY-A#-major-saw-44100 | key of an I-IV-V-I progression | A# major | A# major | exact | PASS |
| CPP-KEY-A#-major-square-48000 | key of an I-IV-V-I progression | A# major | A# major | exact | PASS |
| CPP-KEY-A#-minor-saw-44100 | key of an I-IV-V-I progression | A# minor | A# minor | exact | PASS |
| CPP-KEY-A#-minor-square-48000 | key of an I-IV-V-I progression | A# minor | A# minor | exact | PASS |
| CPP-KEY-B-major-saw-44100 | key of an I-IV-V-I progression | B major | B major | exact | PASS |
| CPP-KEY-B-major-square-48000 | key of an I-IV-V-I progression | B major | B major | exact | PASS |
| CPP-KEY-B-minor-saw-44100 | key of an I-IV-V-I progression | B minor | B minor | exact | PASS |
| CPP-KEY-B-minor-square-48000 | key of an I-IV-V-I progression | B minor | B minor | exact | PASS |
| CPP-KEY-GATE-drums | gate | no key | percussive | any gate except ok | PASS |
| CPP-KEY-GATE-noise | gate | no key | percussive | any gate except ok | PASS |
| CPP-KEY-GATE-single-note | gate | no key | static_harmony | any gate except ok | PASS |
| CPP-KEY3-AEOLIAN-C-i-VI-III-VII | key of a natural-minor loop starting on i | C minor | C minor (opening_bass) | exact | PASS |
| CPP-KEY3-AEOLIAN-C#-i-VI-III-VII | key of a natural-minor loop starting on i | C# minor | C# minor (opening_bass) | exact | PASS |
| CPP-KEY3-AEOLIAN-D-i-VI-III-VII | key of a natural-minor loop starting on i | D minor | D minor (opening_bass) | exact | PASS |
| CPP-KEY3-AEOLIAN-D#-i-VI-III-VII | key of a natural-minor loop starting on i | D# minor | D# minor (opening_bass) | exact | PASS |
| CPP-KEY3-AEOLIAN-E-i-VI-III-VII | key of a natural-minor loop starting on i | E minor | E minor (opening_bass) | exact | PASS |
| CPP-KEY3-AEOLIAN-F-i-VI-III-VII | key of a natural-minor loop starting on i | F minor | F minor (opening_bass) | exact | PASS |
| CPP-KEY3-AEOLIAN-F#-i-VI-III-VII | key of a natural-minor loop starting on i | F# minor | F# minor (opening_bass) | exact | PASS |
| CPP-KEY3-AEOLIAN-G-i-VI-III-VII | key of a natural-minor loop starting on i | G minor | G minor (opening_bass) | exact | PASS |
| CPP-KEY3-AEOLIAN-G#-i-VI-III-VII | key of a natural-minor loop starting on i | G# minor | G# minor (opening_bass) | exact | PASS |
| CPP-KEY3-AEOLIAN-A-i-VI-III-VII | key of a natural-minor loop starting on i | A minor | A minor (opening_bass) | exact | PASS |
| CPP-KEY3-AEOLIAN-A#-i-VI-III-VII | key of a natural-minor loop starting on i | A# minor | A# minor (opening_bass) | exact | PASS |
| CPP-KEY3-AEOLIAN-B-i-VI-III-VII | key of a natural-minor loop starting on i | B minor | B minor (opening_bass) | exact | PASS |
| CPP-KEY3-SINGLE-reese-26-3saws-10c | a single detuned note has no key | no key | static_harmony (single series) | any gate except ok | PASS |
| CPP-KEY3-SINGLE-reese-26-5saws-20c | a single detuned note has no key | no key | static_harmony (single series) | any gate except ok | PASS |
| CPP-KEY3-SINGLE-reese-26-7saws-25c | a single detuned note has no key | no key | static_harmony (single series) | any gate except ok | PASS |
| CPP-KEY3-SINGLE-reese-29-3saws-10c | a single detuned note has no key | no key | static_harmony (single series) | any gate except ok | PASS |
| CPP-KEY3-SINGLE-reese-29-5saws-20c | a single detuned note has no key | no key | ok: F major | any gate except ok | FAIL |
| CPP-KEY3-SINGLE-reese-29-7saws-25c | a single detuned note has no key | no key | static_harmony (single series) | any gate except ok | PASS |
| CPP-KEY3-SINGLE-reese-33-3saws-10c | a single detuned note has no key | no key | static_harmony (single series) | any gate except ok | PASS |
| CPP-KEY3-SINGLE-reese-33-5saws-20c | a single detuned note has no key | no key | static_harmony (single series) | any gate except ok | PASS |
| CPP-KEY3-SINGLE-reese-33-7saws-25c | a single detuned note has no key | no key | static_harmony (single series) | any gate except ok | PASS |
| CPP-KEY3-SINGLE-reese-38-3saws-10c | a single detuned note has no key | no key | static_harmony (single series) | any gate except ok | PASS |
| CPP-KEY3-SINGLE-reese-38-5saws-20c | a single detuned note has no key | no key | static_harmony (single series) | any gate except ok | PASS |
| CPP-KEY3-SINGLE-reese-38-7saws-25c | a single detuned note has no key | no key | static_harmony | any gate except ok | PASS |
| CPP-OCT-saw-28-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-saw-28-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-saw-28-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-saw-40-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-saw-40-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-saw-40-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-saw-52-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-saw-52-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-saw-52-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-saw-64-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-saw-64-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-saw-64-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-saw-76-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-saw-76-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-saw-76-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-square-28-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-square-28-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-square-28-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-square-40-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-square-40-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-square-40-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-square-52-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-square-52-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-square-52-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-square-64-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-square-64-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-square-64-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-square-76-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-square-76-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-square-76-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-sine-28-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-sine-28-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-sine-28-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-sine-40-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-sine-40-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-sine-40-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-sine-52-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-sine-52-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-sine-52-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-sine-64-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-sine-64-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-sine-64-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-sine-76-true | verdict for f0 = true | consistent | consistent | exact | PASS |
| CPP-OCT-sine-76-x2 | verdict for f0 = x2 | suspect_high | suspect_high | exact | PASS |
| CPP-OCT-sine-76-half | verdict for f0 = half | suspect_low | suspect_low | exact | PASS |
| CPP-OCT-WEAK-36.71--15dB | verdict for the dominant 2nd harmonic | weak_fundamental | weak_fundamental | exact | PASS |
| CPP-OCT-WEAK-36.71--25dB | verdict for the dominant 2nd harmonic | weak_fundamental | weak_fundamental | exact | PASS |
| CPP-OCT-WEAK-55.00--15dB | verdict for the dominant 2nd harmonic | weak_fundamental | weak_fundamental | exact | PASS |
| CPP-OCT-WEAK-55.00--25dB | verdict for the dominant 2nd harmonic | weak_fundamental | weak_fundamental | exact | PASS |
| CPP-OCT-WEAK-73.42--15dB | verdict for the dominant 2nd harmonic | weak_fundamental | weak_fundamental | exact | PASS |
| CPP-OCT-WEAK-73.42--25dB | verdict for the dominant 2nd harmonic | weak_fundamental | weak_fundamental | exact | PASS |
| CPP-OCT-SHEPARD-C | verdict for an octave stack | ambiguous | ambiguous | exact | PASS |
| CPP-OCT-SHEPARD-F | verdict for an octave stack | ambiguous | ambiguous | exact | PASS |
| CPP-OCT-SHEPARD-A | verdict for an octave stack | ambiguous | ambiguous | exact | PASS |
| CPP-ROOT-saw-24-44100 | root and cents of a steady tone | 24 (23.00 c) | 24 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-24-48000 | root and cents of a steady tone | 24 (23.00 c) | 24 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-30-44100 | root and cents of a steady tone | 30 (23.00 c) | 30 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-30-48000 | root and cents of a steady tone | 30 (23.00 c) | 30 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-36-44100 | root and cents of a steady tone | 36 (23.00 c) | 36 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-36-48000 | root and cents of a steady tone | 36 (23.00 c) | 36 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-42-44100 | root and cents of a steady tone | 42 (23.00 c) | 42 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-42-48000 | root and cents of a steady tone | 42 (23.00 c) | 42 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-48-44100 | root and cents of a steady tone | 48 (23.00 c) | 48 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-48-48000 | root and cents of a steady tone | 48 (23.00 c) | 48 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-54-44100 | root and cents of a steady tone | 54 (23.00 c) | 54 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-54-48000 | root and cents of a steady tone | 54 (23.00 c) | 54 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-60-44100 | root and cents of a steady tone | 60 (23.00 c) | 60 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-60-48000 | root and cents of a steady tone | 60 (23.00 c) | 60 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-66-44100 | root and cents of a steady tone | 66 (23.00 c) | 66 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-66-48000 | root and cents of a steady tone | 66 (23.00 c) | 66 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-72-44100 | root and cents of a steady tone | 72 (23.00 c) | 72 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-72-48000 | root and cents of a steady tone | 72 (23.00 c) | 72 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-78-44100 | root and cents of a steady tone | 78 (23.00 c) | 78 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-78-48000 | root and cents of a steady tone | 78 (23.00 c) | 78 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-84-44100 | root and cents of a steady tone | 84 (23.00 c) | 84 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-saw-84-48000 | root and cents of a steady tone | 84 (23.00 c) | 84 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-square-24-44100 | root and cents of a steady tone | 24 (23.00 c) | 24 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-square-30-44100 | root and cents of a steady tone | 30 (23.00 c) | 30 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-square-36-44100 | root and cents of a steady tone | 36 (23.00 c) | 36 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-square-42-44100 | root and cents of a steady tone | 42 (23.00 c) | 42 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-square-48-44100 | root and cents of a steady tone | 48 (23.00 c) | 48 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-square-54-44100 | root and cents of a steady tone | 54 (23.00 c) | 54 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-square-60-44100 | root and cents of a steady tone | 60 (23.00 c) | 60 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-square-66-44100 | root and cents of a steady tone | 66 (23.00 c) | 66 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-square-72-44100 | root and cents of a steady tone | 72 (23.00 c) | 72 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-square-78-44100 | root and cents of a steady tone | 78 (23.00 c) | 78 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-square-84-44100 | root and cents of a steady tone | 84 (23.00 c) | 84 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-sine-24-44100 | root and cents of a steady tone | 24 (23.00 c) | 24 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-sine-30-44100 | root and cents of a steady tone | 30 (23.00 c) | 30 (23.01 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-sine-36-44100 | root and cents of a steady tone | 36 (23.00 c) | 36 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-sine-42-44100 | root and cents of a steady tone | 42 (23.00 c) | 42 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-sine-48-44100 | root and cents of a steady tone | 48 (23.00 c) | 48 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-sine-54-44100 | root and cents of a steady tone | 54 (23.00 c) | 54 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-sine-60-44100 | root and cents of a steady tone | 60 (23.00 c) | 60 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-sine-66-44100 | root and cents of a steady tone | 66 (23.00 c) | 66 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-sine-72-44100 | root and cents of a steady tone | 72 (23.00 c) | 72 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-sine-78-44100 | root and cents of a steady tone | 78 (23.00 c) | 78 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-sine-84-44100 | root and cents of a steady tone | 84 (23.00 c) | 84 (23.00 c) | exact MIDI, cents +/- 5 | PASS |
| CPP-ROOT-REESE-26-3saws | root of a Reese (+/- 15 cents) | 26 | 26 (0.58 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-26-3saws-lp400 | root of a Reese low-passed at 400 Hz | 26 | 26 (0.23 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-26-5saws | root of a Reese (+/- 15 cents) | 26 | 26 (-0.15 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-26-5saws-lp400 | root of a Reese low-passed at 400 Hz | 26 | 26 (0.04 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-26-7saws | root of a Reese (+/- 15 cents) | 26 | 26 (0.02 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-26-7saws-lp400 | root of a Reese low-passed at 400 Hz | 26 | 26 (-0.32 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-31-3saws | root of a Reese (+/- 15 cents) | 31 | 31 (-0.32 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-31-3saws-lp400 | root of a Reese low-passed at 400 Hz | 31 | 31 (-0.09 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-31-5saws | root of a Reese (+/- 15 cents) | 31 | 31 (-0.63 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-31-5saws-lp400 | root of a Reese low-passed at 400 Hz | 31 | 31 (-0.41 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-31-7saws | root of a Reese (+/- 15 cents) | 31 | 31 (0.12 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-31-7saws-lp400 | root of a Reese low-passed at 400 Hz | 31 | 31 (-0.08 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-38-3saws | root of a Reese (+/- 15 cents) | 38 | 38 (0.08 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-38-3saws-lp400 | root of a Reese low-passed at 400 Hz | 38 | 38 (-0.04 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-38-5saws | root of a Reese (+/- 15 cents) | 38 | 38 (-0.04 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-38-5saws-lp400 | root of a Reese low-passed at 400 Hz | 38 | 38 (-0.38 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-38-7saws | root of a Reese (+/- 15 cents) | 38 | 38 (-0.16 c) | exact MIDI | PASS |
| CPP-ROOT-REESE-38-7saws-lp400 | root of a Reese low-passed at 400 Hz | 38 | 38 (-0.14 c) | exact MIDI | PASS |
| CPP-ROOT-808-28-up12 | held note after an 808 drop (tau 50 ms) | 28 | 28 (0.18 c) | exact MIDI | PASS |
| CPP-ROOT-808-28-up24 | held note after an 808 drop (tau 50 ms) | 28 | 28 (0.23 c) | exact MIDI | PASS |
| CPP-ROOT-808-31-up12 | held note after an 808 drop (tau 50 ms) | 31 | 31 (0.22 c) | exact MIDI | PASS |
| CPP-ROOT-808-31-up24 | held note after an 808 drop (tau 50 ms) | 31 | 31 (0.24 c) | exact MIDI | PASS |
| CPP-ROOT-808-36-up12 | held note after an 808 drop (tau 50 ms) | 36 | 36 (0.21 c) | exact MIDI | PASS |
| CPP-ROOT-808-36-up24 | held note after an 808 drop (tau 50 ms) | 36 | 36 (0.23 c) | exact MIDI | PASS |
| CPP-ROOT-SETTLE-40 | held note after a +7 semitone attack (tau 40 ms) | 40 | 40 (0.12 c) | exact MIDI | PASS |
| CPP-ROOT-SETTLE-52 | held note after a +7 semitone attack (tau 40 ms) | 52 | 52 (0.08 c) | exact MIDI | PASS |
| CPP-ROOT-LONG-40 | root of a 6 s note (first 4 s analysed) | 40 | 40 (0.00 c) | exact MIDI | PASS |
| CPP-ROOT-GATE-weak-fundamental | 41.2 Hz 20 dB under its 2nd harmonic: pitch class, no octave | octave_ambiguous | octave_ambiguous pc 4 | exact gate | PASS |
| CPP-ROOT-GATE-power-chord | C3 + G3 (saw) | not_single_pitch | not_single_pitch | exact gate | PASS |
| CPP-ROOT-GATE-noise | white noise | atonal | atonal | exact gate | PASS |
| CPP-ROOT-GATE-silence | silence | silent | silent | exact gate | PASS |
| CPP-ROOT-GATE-60ms | a 60 ms tone | too_short | too_short | exact gate | PASS |
| CPP-ROOT-GATE-minor-triad | A minor triad: no single root | any gate except ok | atonal | gate not ok | PASS |
| CPP-KEY4-ROTATION-C | i-VI-III-VII and the same chords from III: the same answer | equal | pair D# major / C minor | pair D# major / C minor | identical gate and key | PASS |
| CPP-KEY4-AEOLIAN-C | natural-minor loop from i: no wrong key | C minor, or the pair | pair D# major / C minor | not a wrong key | PASS |
| CPP-KEY4-TONICBASS-C | i-VI-i-VII: no wrong key | C minor, or the pair | C minor (bass) | not a wrong key | PASS |
| CPP-KEY4-ROTATION-C# | i-VI-III-VII and the same chords from III: the same answer | equal | pair E major / C# minor | pair E major / C# minor | identical gate and key | PASS |
| CPP-KEY4-AEOLIAN-C# | natural-minor loop from i: no wrong key | C# minor, or the pair | pair E major / C# minor | not a wrong key | PASS |
| CPP-KEY4-TONICBASS-C# | i-VI-i-VII: no wrong key | C# minor, or the pair | C# minor (bass) | not a wrong key | PASS |
| CPP-KEY4-ROTATION-D | i-VI-III-VII and the same chords from III: the same answer | equal | pair F major / D minor | pair F major / D minor | identical gate and key | PASS |
| CPP-KEY4-AEOLIAN-D | natural-minor loop from i: no wrong key | D minor, or the pair | pair F major / D minor | not a wrong key | PASS |
| CPP-KEY4-TONICBASS-D | i-VI-i-VII: no wrong key | D minor, or the pair | D minor (bass) | not a wrong key | PASS |
| CPP-KEY4-ROTATION-D# | i-VI-III-VII and the same chords from III: the same answer | equal | pair F# major / D# minor | pair F# major / D# minor | identical gate and key | PASS |
| CPP-KEY4-AEOLIAN-D# | natural-minor loop from i: no wrong key | D# minor, or the pair | pair F# major / D# minor | not a wrong key | PASS |
| CPP-KEY4-TONICBASS-D# | i-VI-i-VII: no wrong key | D# minor, or the pair | D# minor (bass) | not a wrong key | PASS |
| CPP-KEY4-ROTATION-E | i-VI-III-VII and the same chords from III: the same answer | equal | pair G major / E minor | pair G major / E minor | identical gate and key | PASS |
| CPP-KEY4-AEOLIAN-E | natural-minor loop from i: no wrong key | E minor, or the pair | pair G major / E minor | not a wrong key | PASS |
| CPP-KEY4-TONICBASS-E | i-VI-i-VII: no wrong key | E minor, or the pair | E minor (bass) | not a wrong key | PASS |
| CPP-KEY4-ROTATION-F | i-VI-III-VII and the same chords from III: the same answer | equal | pair G# major / F minor | pair G# major / F minor | identical gate and key | PASS |
| CPP-KEY4-AEOLIAN-F | natural-minor loop from i: no wrong key | F minor, or the pair | pair G# major / F minor | not a wrong key | PASS |
| CPP-KEY4-TONICBASS-F | i-VI-i-VII: no wrong key | F minor, or the pair | F minor (bass) | not a wrong key | PASS |
| CPP-KEY4-ROTATION-F# | i-VI-III-VII and the same chords from III: the same answer | equal | pair A major / F# minor | pair A major / F# minor | identical gate and key | PASS |
| CPP-KEY4-AEOLIAN-F# | natural-minor loop from i: no wrong key | F# minor, or the pair | pair A major / F# minor | not a wrong key | PASS |
| CPP-KEY4-TONICBASS-F# | i-VI-i-VII: no wrong key | F# minor, or the pair | F# minor (bass) | not a wrong key | PASS |
| CPP-KEY4-ROTATION-G | i-VI-III-VII and the same chords from III: the same answer | equal | pair A# major / G minor | pair A# major / G minor | identical gate and key | PASS |
| CPP-KEY4-AEOLIAN-G | natural-minor loop from i: no wrong key | G minor, or the pair | pair A# major / G minor | not a wrong key | PASS |
| CPP-KEY4-TONICBASS-G | i-VI-i-VII: no wrong key | G minor, or the pair | G minor (bass) | not a wrong key | PASS |
| CPP-KEY4-ROTATION-G# | i-VI-III-VII and the same chords from III: the same answer | equal | pair B major / G# minor | pair B major / G# minor | identical gate and key | PASS |
| CPP-KEY4-AEOLIAN-G# | natural-minor loop from i: no wrong key | G# minor, or the pair | pair B major / G# minor | not a wrong key | PASS |
| CPP-KEY4-TONICBASS-G# | i-VI-i-VII: no wrong key | G# minor, or the pair | G# minor (bass) | not a wrong key | PASS |
| CPP-KEY4-ROTATION-A | i-VI-III-VII and the same chords from III: the same answer | equal | pair C major / A minor | pair C major / A minor | identical gate and key | PASS |
| CPP-KEY4-AEOLIAN-A | natural-minor loop from i: no wrong key | A minor, or the pair | pair C major / A minor | not a wrong key | PASS |
| CPP-KEY4-TONICBASS-A | i-VI-i-VII: no wrong key | A minor, or the pair | A minor (bass) | not a wrong key | PASS |
| CPP-KEY4-ROTATION-A# | i-VI-III-VII and the same chords from III: the same answer | equal | pair C# major / A# minor | pair C# major / A# minor | identical gate and key | PASS |
| CPP-KEY4-AEOLIAN-A# | natural-minor loop from i: no wrong key | A# minor, or the pair | pair C# major / A# minor | not a wrong key | PASS |
| CPP-KEY4-TONICBASS-A# | i-VI-i-VII: no wrong key | A# minor, or the pair | A# minor (bass) | not a wrong key | PASS |
| CPP-KEY4-ROTATION-B | i-VI-III-VII and the same chords from III: the same answer | equal | pair D major / B minor | pair D major / B minor | identical gate and key | PASS |
| CPP-KEY4-AEOLIAN-B | natural-minor loop from i: no wrong key | B minor, or the pair | pair D major / B minor | not a wrong key | PASS |
| CPP-KEY4-TONICBASS-B | i-VI-i-VII: no wrong key | B minor, or the pair | B minor (bass) | not a wrong key | PASS |
| CPP-KEY4-SINGLE-reese-26-3saws-10c | a single detuned note has no key (key/0.4.0) | no key | static_harmony | any gate except ok or relative_ambiguous | PASS |
| CPP-KEY4-SINGLE-reese-26-5saws-20c | a single detuned note has no key (key/0.4.0) | no key | static_harmony | any gate except ok or relative_ambiguous | PASS |
| CPP-KEY4-SINGLE-reese-26-7saws-25c | a single detuned note has no key (key/0.4.0) | no key | static_harmony | any gate except ok or relative_ambiguous | PASS |
| CPP-KEY4-SINGLE-reese-29-3saws-10c | a single detuned note has no key (key/0.4.0) | no key | static_harmony | any gate except ok or relative_ambiguous | PASS |
| CPP-KEY4-SINGLE-reese-29-5saws-20c | a single detuned note has no key (key/0.4.0) | no key | ok: F major | any gate except ok or relative_ambiguous | FAIL |
| CPP-KEY4-SINGLE-reese-29-7saws-25c | a single detuned note has no key (key/0.4.0) | no key | static_harmony | any gate except ok or relative_ambiguous | PASS |
| CPP-KEY4-SINGLE-reese-33-3saws-10c | a single detuned note has no key (key/0.4.0) | no key | static_harmony | any gate except ok or relative_ambiguous | PASS |
| CPP-KEY4-SINGLE-reese-33-5saws-20c | a single detuned note has no key (key/0.4.0) | no key | static_harmony | any gate except ok or relative_ambiguous | PASS |
| CPP-KEY4-SINGLE-reese-33-7saws-25c | a single detuned note has no key (key/0.4.0) | no key | static_harmony | any gate except ok or relative_ambiguous | PASS |
| CPP-KEY4-SINGLE-reese-38-3saws-10c | a single detuned note has no key (key/0.4.0) | no key | static_harmony | any gate except ok or relative_ambiguous | PASS |
| CPP-KEY4-SINGLE-reese-38-5saws-20c | a single detuned note has no key (key/0.4.0) | no key | static_harmony | any gate except ok or relative_ambiguous | PASS |
| CPP-KEY4-SINGLE-reese-38-7saws-25c | a single detuned note has no key (key/0.4.0) | no key | static_harmony | any gate except ok or relative_ambiguous | PASS |
| CPP-TEMPO41-THREEHITS-kick-0.30s-cut | three equally spaced hits: no tempo | no tempo | not_rhythmic, hits 3 | any gate except ok | PASS |
| CPP-TEMPO41-THREEHITS-kick-0.30s-faded | three equally spaced hits: no tempo | no tempo | not_rhythmic | any gate except ok | PASS |
| CPP-TEMPO41-THREEHITS-kick-0.45s-cut | three equally spaced hits: no tempo | no tempo | not_rhythmic, hits 3 | any gate except ok | PASS |
| CPP-TEMPO41-THREEHITS-kick-0.45s-faded | three equally spaced hits: no tempo | no tempo | not_rhythmic | any gate except ok | PASS |
| CPP-TEMPO41-THREEHITS-kick-0.60s-cut | three equally spaced hits: no tempo | no tempo | not_rhythmic, hits 3 | any gate except ok | PASS |
| CPP-TEMPO41-THREEHITS-kick-0.60s-faded | three equally spaced hits: no tempo | no tempo | not_rhythmic | any gate except ok | PASS |
| CPP-TEMPO41-THREEHITS-snare-0.30s-cut | three equally spaced hits: no tempo | no tempo | not_rhythmic | any gate except ok | PASS |
| CPP-TEMPO41-THREEHITS-snare-0.30s-faded | three equally spaced hits: no tempo | no tempo | not_rhythmic | any gate except ok | PASS |
| CPP-TEMPO41-THREEHITS-snare-0.45s-cut | three equally spaced hits: no tempo | no tempo | not_rhythmic | any gate except ok | PASS |
| CPP-TEMPO41-THREEHITS-snare-0.45s-faded | three equally spaced hits: no tempo | no tempo | not_rhythmic | any gate except ok | PASS |
| CPP-TEMPO41-THREEHITS-snare-0.60s-cut | three equally spaced hits: no tempo | no tempo | not_rhythmic | any gate except ok | PASS |
| CPP-TEMPO41-THREEHITS-snare-0.60s-faded | three equally spaced hits: no tempo | no tempo | not_rhythmic | any gate except ok | PASS |
| CPP-TEMPO41-LOOP-128-p0 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-128-p0 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 64.000, 256.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-128-p1 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-128-p1 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 64.000, 256.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-128-p2 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-128-p2 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 64.000, 256.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-128-p3 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-128-p3 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 64.000, 256.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-128-p6 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-128-p6 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 64.000, 256.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-128-p7 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 128.00 | 128.0000 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-128-p7 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 64.000, 256.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-170-p0 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 170.00 | 170.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-170-p0 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 85.000, 340.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-170-p1 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 170.00 | 170.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-170-p1 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 85.000, 340.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-170-p2 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 170.00 | 170.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-170-p2 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 85.000, 340.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-170-p3 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 170.00 | 170.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-170-p3 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 85.000, 340.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-170-p6 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 170.00 | 170.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-170-p6 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 85.000, 340.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-170-p7 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 170.00 | 170.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-170-p7 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 85.000, 340.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-174-p0 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-174-p0 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 87.000, 348.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-174-p1 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-174-p1 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 87.000, 348.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-174-p2 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-174-p2 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 87.000, 348.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-174-p3 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-174-p3 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 87.000, 348.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-174-p6 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-174-p6 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 87.000, 348.000 | within 1e-9 BPM | PASS |
| CPP-TEMPO41-LOOP-174-p7 | BPM of a trimmed 4-bar loop (tempo/0.4.1) | 174.00 | 174.0002 snapped | +/- 0.01, snapped | PASS |
| CPP-TEMPO41-ALT-174-p7 | half-time and double-time alternatives of the reported tempo | T/2 and 2T | 87.000, 348.000 | within 1e-9 BPM | PASS |
| CPP-ROOT4-CANDIDATES-weak-33-12dB | weak fundamental: octave candidates | 33 and another octave | 21, 33, 45 | the note and another octave | PASS |
| CPP-ROOT4-SAME-weak-33-12dB | weak fundamental: decisions as root-note/0.3.0 | ok 33 | ok 33 | identical | PASS |
| CPP-ROOT4-CANDIDATES-weak-33-20dB | weak fundamental: octave candidates | 33 and another octave | 21, 33, 45 | the note and another octave | PASS |
| CPP-ROOT4-SAME-weak-33-20dB | weak fundamental: decisions as root-note/0.3.0 | ok 33 | ok 33 | identical | PASS |
| CPP-ROOT4-CANDIDATES-weak-41-12dB | weak fundamental: octave candidates | 41 and another octave | 29, 41, 53 | the note and another octave | PASS |
| CPP-ROOT4-SAME-weak-41-12dB | weak fundamental: decisions as root-note/0.3.0 | ok 41 | ok 41 | identical | PASS |
| CPP-ROOT4-CANDIDATES-weak-41-20dB | weak fundamental: octave candidates | 41 and another octave | 29, 41, 53 | the note and another octave | PASS |
| CPP-ROOT4-SAME-weak-41-20dB | weak fundamental: decisions as root-note/0.3.0 | ok 41 | ok 41 | identical | PASS |
| CPP-ROOT4-CANDIDATES-weak-47-12dB | weak fundamental: octave candidates | 47 and another octave | 35, 47, 59 | the note and another octave | PASS |
| CPP-ROOT4-SAME-weak-47-12dB | weak fundamental: decisions as root-note/0.3.0 | ok 47 | ok 47 | identical | PASS |
| CPP-ROOT4-CANDIDATES-weak-47-20dB | weak fundamental: octave candidates | 47 and another octave | 35, 47, 59 | the note and another octave | PASS |
| CPP-ROOT4-SAME-weak-47-20dB | weak fundamental: decisions as root-note/0.3.0 | ok 47 | ok 47 | identical | PASS |
| CPP-ROOT4-CANDIDATES-reese-24-3saws | Reese: octave candidates | 24 and another octave | 12, 24, 36 | the note and another octave | PASS |
| CPP-ROOT4-SAME-reese-24-3saws | Reese: decisions as root-note/0.3.0 | ok 24 | ok 24 | identical | PASS |
| CPP-ROOT4-CANDIDATES-reese-24-3saws-lp300 | low-passed Reese: octave candidates | 24 and another octave | 12, 24, 36 | the note and another octave | PASS |
| CPP-ROOT4-SAME-reese-24-3saws-lp300 | low-passed Reese: decisions as root-note/0.3.0 | ok 24 | ok 24 | identical | PASS |
| CPP-ROOT4-CANDIDATES-reese-24-7saws | Reese: octave candidates | 24 and another octave | 12, 24, 36 | the note and another octave | PASS |
| CPP-ROOT4-SAME-reese-24-7saws | Reese: decisions as root-note/0.3.0 | ok 24 | ok 24 | identical | PASS |
| CPP-ROOT4-CANDIDATES-reese-24-7saws-lp300 | low-passed Reese: octave candidates | 24 and another octave | 12, 24, 36 | the note and another octave | PASS |
| CPP-ROOT4-SAME-reese-24-7saws-lp300 | low-passed Reese: decisions as root-note/0.3.0 | ok 24 | ok 24 | identical | PASS |
| CPP-ROOT4-CANDIDATES-reese-28-3saws | Reese: octave candidates | 28 and another octave | 16, 28, 40 | the note and another octave | PASS |
| CPP-ROOT4-SAME-reese-28-3saws | Reese: decisions as root-note/0.3.0 | ok 28 | ok 28 | identical | PASS |
| CPP-ROOT4-CANDIDATES-reese-28-3saws-lp300 | low-passed Reese: octave candidates | 28 and another octave | 16, 28, 40 | the note and another octave | PASS |
| CPP-ROOT4-SAME-reese-28-3saws-lp300 | low-passed Reese: decisions as root-note/0.3.0 | ok 28 | ok 28 | identical | PASS |
| CPP-ROOT4-CANDIDATES-reese-28-7saws | Reese: octave candidates | 28 and another octave | 16, 28, 40 | the note and another octave | PASS |
| CPP-ROOT4-SAME-reese-28-7saws | Reese: decisions as root-note/0.3.0 | ok 28 | ok 28 | identical | PASS |
| CPP-ROOT4-CANDIDATES-reese-28-7saws-lp300 | low-passed Reese: octave candidates | 28 and another octave | 16, 28, 40 | the note and another octave | PASS |
| CPP-ROOT4-SAME-reese-28-7saws-lp300 | low-passed Reese: decisions as root-note/0.3.0 | ok 28 | ok 28 | identical | PASS |
| CPP-ROOT4-CANDIDATES-reese-33-3saws | Reese: octave candidates | 33 and another octave | 21, 33, 45 | the note and another octave | PASS |
| CPP-ROOT4-SAME-reese-33-3saws | Reese: decisions as root-note/0.3.0 | ok 33 | ok 33 | identical | PASS |
| CPP-ROOT4-CANDIDATES-reese-33-3saws-lp300 | low-passed Reese: octave candidates | 33 and another octave | 21, 33, 45 | the note and another octave | PASS |
| CPP-ROOT4-SAME-reese-33-3saws-lp300 | low-passed Reese: decisions as root-note/0.3.0 | ok 33 | ok 33 | identical | PASS |
| CPP-ROOT4-CANDIDATES-reese-33-7saws | Reese: octave candidates | 33 and another octave | 21, 33, 45 | the note and another octave | PASS |
| CPP-ROOT4-SAME-reese-33-7saws | Reese: decisions as root-note/0.3.0 | ok 33 | ok 33 | identical | PASS |
| CPP-ROOT4-CANDIDATES-reese-33-7saws-lp300 | low-passed Reese: octave candidates | 33 and another octave | 21, 33, 45 | the note and another octave | PASS |
| CPP-ROOT4-SAME-reese-33-7saws-lp300 | low-passed Reese: decisions as root-note/0.3.0 | ok 33 | ok 33 | identical | PASS |
| CPP-WRITTEN-agree | relation (written-compare/0.1.0) | agree | agree | exact | PASS |
| CPP-WRITTEN-other-convention | relation (written-compare/0.1.0) | other_convention | other_convention | exact | PASS |
| CPP-WRITTEN-octave-conflict | relation (written-compare/0.1.0) | octave_conflict | octave_conflict | exact | PASS |
| CPP-WRITTEN-pc-conflict | relation (written-compare/0.1.0) | pitch_class_conflict | pitch_class_conflict | exact | PASS |
| CPP-WRITTEN-no-octave | relation (written-compare/0.1.0) | pitch_class_agrees | pitch_class_agrees | exact | PASS |
| CPP-WRITTEN-ki64-measured-low | relation (written-compare/0.1.0) | measurement_octave_error | measurement_octave_error | exact | PASS |
| CPP-WRITTEN-ki64-ambiguous | relation (written-compare/0.1.0) | octave_undetermined | octave_undetermined | exact | PASS |
| CPP-WRITTEN-ki64-measured-high | relation (written-compare/0.1.0) | measurement_octave_error | measurement_octave_error | exact | PASS |
| CPP-WRITTEN-c4-pref-agree | relation (written-compare/0.1.0) | agree | agree | exact | PASS |
| CPP-WRITTEN-c4-pref-other | relation (written-compare/0.1.0) | other_convention | other_convention | exact | PASS |
| CPP-WRITTEN-v020-supported | relation (written-compare/0.2.0) | written_octave_supported | written_octave_supported | exact | PASS |
| CPP-WRITTEN-v020-no-partial | relation (written-compare/0.2.0) | octave_undetermined | octave_undetermined | exact | PASS |
| CPP-WRITTEN-v020-consistent-check | relation (written-compare/0.2.0) | other_convention | other_convention | exact | PASS |

**463 PASS, 2 FAIL, 0 ERROR** of 465 gating rows (105.9 s on this machine; not a performance figure).

## Characterisation (reported, not gating)

| ID | Quantity | Reference | Measured | Tolerance | Status | Why not gating |
|---|---|---|---|---|---|---|
| CPP-TEMPO31-EXC-break-92 | BPM of a short excerpt (2.60 s) | 92.00 | 91.9162 (half-beat) | Accuracy 1 (4 %) | PASS | F-D7 is partly fixed (fresh4 EXC 21/24, fresh5 EXC 19/24 with tempo/0.3.1-proto) |
| CPP-TEMPO31-EXC-break-96 | BPM of a short excerpt (2.75 s) | 96.00 | 96.0231 (half-beat) | Accuracy 1 (4 %) | PASS | F-D7 is partly fixed (fresh4 EXC 21/24, fresh5 EXC 19/24 with tempo/0.3.1-proto) |
| CPP-TEMPO31-EXC-break-100 | BPM of a short excerpt (2.90 s) | 100.00 | 99.9112 (half-beat) | Accuracy 1 (4 %) | PASS | F-D7 is partly fixed (fresh4 EXC 21/24, fresh5 EXC 19/24 with tempo/0.3.1-proto) |
| CPP-TEMPO31-EXC-break-104 | BPM of a short excerpt (3.05 s) | 104.00 | 104.0589 (half-beat) | Accuracy 1 (4 %) | PASS | F-D7 is partly fixed (fresh4 EXC 21/24, fresh5 EXC 19/24 with tempo/0.3.1-proto) |
| CPP-TEMPO31-EXC-two_step-110 | BPM of a short excerpt (3.20 s) | 110.00 | 109.9710 (half-beat) | Accuracy 1 (4 %) | PASS | F-D7 is partly fixed (fresh4 EXC 21/24, fresh5 EXC 19/24 with tempo/0.3.1-proto) |
| CPP-TEMPO31-EXC-two_step-118 | BPM of a short excerpt (3.35 s) | 118.00 | 118.0903 (half-beat) | Accuracy 1 (4 %) | PASS | F-D7 is partly fixed (fresh4 EXC 21/24, fresh5 EXC 19/24 with tempo/0.3.1-proto) |
| CPP-TEMPO40-SPARSE-p6-160-2bar | BPM of a sparse half-time loop (kick and snare only) | 160.00 | gate not_rhythmic | +/- 0.01, snapped | FAIL | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p6-160-4bar | BPM of a sparse half-time loop (kick and snare only) | 160.00 | 160.0000 | +/- 0.01, snapped | PASS | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p6-166-2bar | BPM of a sparse half-time loop (kick and snare only) | 166.00 | gate not_rhythmic | +/- 0.01, snapped | FAIL | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p6-166-4bar | BPM of a sparse half-time loop (kick and snare only) | 166.00 | 166.0001 | +/- 0.01, snapped | PASS | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p6-171-2bar | BPM of a sparse half-time loop (kick and snare only) | 171.00 | gate not_rhythmic | +/- 0.01, snapped | FAIL | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p6-171-4bar | BPM of a sparse half-time loop (kick and snare only) | 171.00 | 171.0000 | +/- 0.01, snapped | PASS | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p6-174-2bar | BPM of a sparse half-time loop (kick and snare only) | 174.00 | gate not_rhythmic | +/- 0.01, snapped | FAIL | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p6-174-4bar | BPM of a sparse half-time loop (kick and snare only) | 174.00 | 174.0002 | +/- 0.01, snapped | PASS | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p7-160-2bar | BPM of a sparse half-time loop (kick and snare only) | 160.00 | 160.0000 | +/- 0.01, snapped | PASS | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p7-160-4bar | BPM of a sparse half-time loop (kick and snare only) | 160.00 | 160.0000 | +/- 0.01, snapped | PASS | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p7-166-2bar | BPM of a sparse half-time loop (kick and snare only) | 166.00 | 166.0001 | +/- 0.01, snapped | PASS | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p7-166-4bar | BPM of a sparse half-time loop (kick and snare only) | 166.00 | 166.0001 | +/- 0.01, snapped | PASS | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p7-171-2bar | BPM of a sparse half-time loop (kick and snare only) | 171.00 | 171.0007 | +/- 0.01, snapped | PASS | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p7-171-4bar | BPM of a sparse half-time loop (kick and snare only) | 171.00 | 171.0000 | +/- 0.01, snapped | PASS | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p7-174-2bar | BPM of a sparse half-time loop (kick and snare only) | 174.00 | 174.0002 | +/- 0.01, snapped | PASS | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-TEMPO40-SPARSE-p7-174-4bar | BPM of a sparse half-time loop (kick and snare only) | 174.00 | 174.0002 | +/- 0.01, snapped | PASS | F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto) |
| CPP-KEY4-TONICBASS-DECIDED-C | i-VI-i-VII: the bass decides the pair | C minor (bass) | C minor (bass) | decided, right | PASS | how often the pair is decided is a property of the method, not a fault |
| CPP-KEY4-TONICBASS-DECIDED-C# | i-VI-i-VII: the bass decides the pair | C# minor (bass) | C# minor (bass) | decided, right | PASS | how often the pair is decided is a property of the method, not a fault |
| CPP-KEY4-TONICBASS-DECIDED-D | i-VI-i-VII: the bass decides the pair | D minor (bass) | D minor (bass) | decided, right | PASS | how often the pair is decided is a property of the method, not a fault |
| CPP-KEY4-TONICBASS-DECIDED-D# | i-VI-i-VII: the bass decides the pair | D# minor (bass) | D# minor (bass) | decided, right | PASS | how often the pair is decided is a property of the method, not a fault |
| CPP-KEY4-TONICBASS-DECIDED-E | i-VI-i-VII: the bass decides the pair | E minor (bass) | E minor (bass) | decided, right | PASS | how often the pair is decided is a property of the method, not a fault |
| CPP-KEY4-TONICBASS-DECIDED-F | i-VI-i-VII: the bass decides the pair | F minor (bass) | F minor (bass) | decided, right | PASS | how often the pair is decided is a property of the method, not a fault |
| CPP-KEY4-TONICBASS-DECIDED-F# | i-VI-i-VII: the bass decides the pair | F# minor (bass) | F# minor (bass) | decided, right | PASS | how often the pair is decided is a property of the method, not a fault |
| CPP-KEY4-TONICBASS-DECIDED-G | i-VI-i-VII: the bass decides the pair | G minor (bass) | G minor (bass) | decided, right | PASS | how often the pair is decided is a property of the method, not a fault |
| CPP-KEY4-TONICBASS-DECIDED-G# | i-VI-i-VII: the bass decides the pair | G# minor (bass) | G# minor (bass) | decided, right | PASS | how often the pair is decided is a property of the method, not a fault |
| CPP-KEY4-TONICBASS-DECIDED-A | i-VI-i-VII: the bass decides the pair | A minor (bass) | A minor (bass) | decided, right | PASS | how often the pair is decided is a property of the method, not a fault |
| CPP-KEY4-TONICBASS-DECIDED-A# | i-VI-i-VII: the bass decides the pair | A# minor (bass) | A# minor (bass) | decided, right | PASS | how often the pair is decided is a property of the method, not a fault |
| CPP-KEY4-TONICBASS-DECIDED-B | i-VI-i-VII: the bass decides the pair | B minor (bass) | B minor (bass) | decided, right | PASS | how often the pair is decided is a property of the method, not a fault |
| CPP-TEMPO41-HITS-4 | 4 equally spaced kicks | reported only | 149.80 BPM | - | PASS | four or five hits keep a tempo under 0.4.1 (E-116), for the reviewer |
| CPP-TEMPO41-HITS-5 | 5 equally spaced kicks | reported only | 149.73 BPM | - | PASS | four or five hits keep a tempo under 0.4.1 (E-116), for the reviewer |

**Characterisation: 32 PASS, 4 FAIL, 0 ERROR** of 36 rows.
