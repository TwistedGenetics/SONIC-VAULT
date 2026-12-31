# Review 13: what it decides and what it asks for

Working list of [INDEPENDENT-REVIEW.md](INDEPENDENT-REVIEW.md) (`78d277eb`), accepted by the owner in D-74; designs approved in D-75. The review's own text wins.

| # | Requirement | State |
|---|---|---|
| R13-1 | SV-ENG-053 goes into the next Mac candidate; K5's exception written openly; open until real Apple Silicon has run it | done as far as Linux goes; **open** until a Mac has run it; the check for the Mac is written |
| R13-2 | The disposable store may drop its least used files; never originals, recipes, sounds in use, exports, archived versions; never another key | done; one real fault found and corrected |
| R13-3 | G4: new method version, frozen stress set, fresh held-out set; no fade-in, no weaker limit; Slices and 1.1 stay off | `/3`: G4 PASS on natural breaks; stress **FAIL**; off |
| R13-4 | G6: 25 ms where a gap fade works; exact border at every rate; named refusal | done, exact at 19 rates |
| R13-5 | Real breaks: marked by hand before any run, a part checked by the owner, held-out part, private | nine breaks marked from pictures; owner's marks and answer awaited; **NOT RUN** |
| R13-6 | Break Out in the app after the design approval; MIDI 36 first; real export service; then a real SFZ player and Ableton | in the app; Ableton and a real SFZ player not tried |
| R13-7 | Next Mac candidate: A, Break Out, filter, peak and output together; shaper only when its failure is resolved | in `0986cfb9`; shaper hidden: [question](../review-14/EARLY-QUESTION.md) |
| R13-8 | Designs: nine, exactly as drawn; keyboard, focus, smallest size | built; differences listed in the [picture document](../review-14/) |
| R13-9 | Scan latency 271 ms: repeat, distribution, load; limit unchanged | **corrected, it was a fault of the product:** 122 ms at most in 20 ThreadSanitizer runs |
| R13-10 | Two pictures: diagnose | done: [cause](../review-14/PICTURES.md); no fault; new references need the owner |
| R13-11 | Older apps on the exact joint candidate; no 1.1 written by accident | done with `480edb50` on this commit, with all three on `0b38ae2c`: 0 unsafe |
| R13-12 | A targeted app run under sanitizers | done: 0 reports, 0 races; two time limits fail in the slow builds |
| R13-13 | Package 14 with the eight parts of D-74 | [ready](../review-14/README.md) |
