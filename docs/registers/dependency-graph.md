# Dependency graph between streams

Parallel development (D-29). Solid arrows: a production dependency. Dashed: development proceeds now
against a contract and a mock ([integration contracts](../architecture/INTEGRATION-CONTRACTS.md)).

```mermaid
flowchart LR
  P1["Phase 1 code<br/>(Stream A, lead)"]
  B["B Library organisation"]
  C["C Sample editor"]
  D["D AI and DSP"]
  E["E Similarity"]
  F["F Export and packs"]
  P1 --> B & C & D
  D -->|C2 embeddings| E
  B -->|C3 collections| F
  C -->|C4 render| F
  F -->|C6 render cache| C
  P1 -->|C1 PCM, C5 provenance| C & D & E
  B -. smart folders read .-> D
  E -. near duplicates .-> B
```

| Consumer | Needs | From | Contract | Until it is available |
|---|---|---|---|---|
| B | catalogue, search, groups and icons (schema 2) | Phase 1 | existing | available |
| C | exact PCM | Phase 1 | C1 | `AudioReader` + deinterleave |
| C | rendered-audio cache | F | C6 | C writes renders to a temporary store in tests |
| D | PCM, provenance | Phase 1 | C1, C5 | available |
| E | embeddings and features | D | C2 | mock provider with planted neighbours |
| F | collections and pack projects | B | C3 | in-memory tree |
| F | rendering of virtual samples | C | C4 | mock renderer (synthetic tone, recipe hash in name) |
| GUI | everything above | B–F | all | mockups first (owner approval), then integration |

Production integration order follows the arrows: B, C and D first; E after D's C2 is integrated; F
after B's C3 and C's C4. Prototypes and architecture for E and F proceed now.
