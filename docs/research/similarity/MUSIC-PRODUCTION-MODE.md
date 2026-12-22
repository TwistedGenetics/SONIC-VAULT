# Investigation: an optional Music Production Mode (D-47)

**Status.** An investigation note, nothing implemented.
- **What the owner asked** (D-47): investigate an optional mode that **suspends or limits background analysis and indexing** without affecting **auditioning, browsing or existing searches**.
- **Ownership.**
  - Indexing is Stream E's. Analysis scheduling (the scanner and the analysis worker) is Stream A's.
  - This note describes the interface Stream E would need. It does not change A's code.

## 1. What the mode must and must not touch

| Must keep working, unchanged | May be suspended or limited |
|---|---|
| auditioning (the audio engine; in-process decoding of the file being played, ADR-0006) | the scan's decoding and analysis (analysis worker processes) |
| browsing (database reads, waveform overviews already cached) | embedding computation (the analysis worker, Stream D's provider) |
| existing searches, including "Find Similar" on the indexes already built | index inserts, merges, rebuilds and training (Stream E) |
| saving your edits and decisions | near-duplicate and pitch-variant verification jobs (Stream E, in the worker) |

**Consequences for search.** An index that is behind the library stays usable:
- items added while indexing is suspended are not yet searchable by similarity;
- the interface says how many are waiting;
- no result is wrong because of the mode, only incomplete, and that incompleteness is shown.

## 2. What Stream E's side does already, and what it lacks

**Already true:**
- **No threads of its own.** Search runs on the caller's search thread; inserts and builds run where they are called.
- **Cheap insert queues.** Every index takes inserts into a delta list in microseconds (IVF), or into the graph (HNSW).
- **Persistence.** Index files are saved and loaded, so a suspended build loses nothing that was saved.
- **Search during a suspended merge.** Search keeps working whatever its state. Inserts that are not yet merged are scored exactly from the delta list.

**Lacking:**
- **No resumable build.** IVF training and an HNSW build run to the end once started.
- **No resource limits of its own.** That is the reviewer's "configurable background-indexing resource limits" (D-47), not implemented.

## 3. The indexing side of the mode (Stream E; proposed, not implemented)

An **indexing governor** in `sv_similarity`, used by whatever thread runs indexing work:

```cpp
struct IndexingLimits
{
    bool suspended = false;            // Music Production Mode "suspend": no indexing work starts
    double maxDutyCycle = 1.0;         // fraction of wall time indexing may use (0.1 = 10 %)
    int maxThreads = 1;                // indexing never uses more
    std::size_t maxBuildMemory = 0;    // bytes for build scratch (training samples, graph buffers); 0 = default
};
class IndexingGovernor
{
public:
    void setLimits (IndexingLimits);   // any thread, any time (atomic)
    /** Called between units of work (one insert, one batch of 256 encodings, one k-means iteration).
        Sleeps as the duty cycle requires; returns false while suspended, so the caller checkpoints and stops. */
    bool mayContinue();
};
```

- **Granularity.** Every long operation is split into units of a few milliseconds that can stop between any two:
  - HNSW: one insert;
  - IVF: one k-means iteration, or one encoding batch.
- **Resumable training and builds.**
  - An interrupted IVF training is restarted from its saved centroids. An interrupted HNSW build is saved as a valid partial graph, because each insert leaves a consistent graph.
  - The loaded index then continues from the next item.
- **Measured before it is claimed.** For each limit setting:
  - the build time;
  - the latency of searches running at the same time;
  - for the reviewer's targets, the audio engine's callback timing during indexing, measured with the audio thread hooks (rule 3).

## 4. What Stream E needs from Stream A (analysis scheduling)

A process-wide **background-work policy** that the scanner, the analysis worker and the indexing governor all read. It would be set by the interface, or later by the audio engine's activity:

| Need | Why | Suggested shape |
|---|---|---|
| One switch, three states: normal, limited, suspended | the mode itself | `BackgroundPolicy { mode; maxWorkers; maxDutyCycle; }` published atomically, observable without locks |
| The scanner obeys it | analysis is most of the background load | `Scanner::pause()`, `resume()` and `setWorkerLimit()` exist already (SV-R26); the policy would drive them |
| The analysis worker obeys it at job boundaries | embeddings and verification run there | jobs are already units (one file); the worker checks the policy between jobs, and lowers its process priority or QoS in "limited" (ADR-0006 names process priority as the throttle) |
| A signal when the policy changes | E's governor must stop between units | a callback or a generation counter |
| Visibility | you see what waits | a count of files waiting per stage, which `stageCounts()` already gives for analysis; E adds "waiting for the similarity index" |

**Stream A's code is not changed by Stream E.** This table is a request for A's design.

## 5. Questions

**For the owner:**
- Should the mode be switched by hand only, or also suggested automatically, for example while a DAW is running or while the audio engine is playing?
- In "limited", is a single fixed setting enough (for example one worker at low priority), or does it need a slider?

**For the lead (Stream A):**
- Is a process-wide policy object the preferred shape, or should each component receive its limits from the app?

**For the reviewer:**
- What should "without affecting auditioning" be measured as? A proposal: no audio dropouts, plus callback-time percentiles unchanged within their noise, with indexing at its limits.
