# How detected onsets are matched with annotated hits: `tg.eval.match/2`

30 December 2026. Written and committed before the new detector, its development sounds and every result (Review 09 section 4).
The old rule and the old instrument `tg.eval.onset/1` stay as they are, with their results.

1. **Places.** Annotated hits `h_1 < h_2 < ...` and detections `d_1 < d_2 < ...`, in seconds. For a processed break a hit's place is `rhe ((hit - start) x ratio)` frames, the place of its slice in the
   specification. It never comes from the audio. The detector gets the audio and the rate, and nothing else: no markers, no ratio, no tempo, no count.
2. **Tolerance:** a pair is allowed when `|d - h| <= 20 ms` (as T3 of the S-5 criteria and as before). The same for all conditions.
3. **One to one:** both lists are walked in time order. If the pair is allowed it is taken and both are used up; if not, the earlier of the two is left alone. With one tolerance for all this gives the
   greatest possible number of pairs. So a detection never counts for two hits, and a hit never excuses two detections.
4. **Extra onset:** every detection without a pair. Stricter than before: until now an unpaired detection near a hit was not counted.
5. **R1** = paired hits / all annotated hits. **R2** = hits paired in the output *and* in the unprocessed break / hits paired in the unprocessed break. The same hit, by its number.
6. **Limits, not changed:** recall at least 0.95; extra onsets at most hits / 7. For each set, ratio and tail over all its breaks together.
7. **Qualification first.** The detector may judge the product only when, on held-out **unprocessed** breaks, dense and separated each, recall is at least 0.95 and extra onsets at most hits / 7.
   It must also notice faults that are put in on purpose (removed, softened and added hits). If it does not qualify, B5 is unresolved.
8. **Reported always:** every condition alone, with the distribution over the breaks (lowest, 10th percentile, median) and the timing errors. A break under the limit is named.
