# Mock C2 embedding provider (Stream E, for integration tests)

**Contract.** [C2 `embedding/1.1`](../../architecture/INTEGRATION-CONTRACTS.md#c2-features-and-embeddings) (adopted in the third increment; the first was written against 1.0).
- **Provider:** Stream D. **Consumer:** Stream E.
- **Header.** Stream D writes `sv::ml::EmbeddingProvider`. This mock implements that interface when it exists, and does not fork it.
- **Until then.** The mock is specified here and implemented in Python as a reference: `prototypes/similarity/mock_embedding.py`, with tests in `test_mock_embedding.py`.

## 1. Purpose

Stream E's integration tests need embeddings before any model exists. The mock gives them:
- **No model files.** Vectors come from nothing but the PCM hash (C1 `pcmHash`), so tests need no model, weights or audio decoding.
- **Determinism.** The same vector every time, on every platform, so expected neighbours can be written into tests.
- **Planted structure.** Near neighbours and families are declared by the fixture, so recall can be tested against a known truth.
- **Versions.** Model versions give different vectors and are never comparable (C2's versioning rule).
- **Failures on request,** to test error paths.

## 2. Identity and output

| C2 field | Mock value |
|---|---|
| `ModelId.name` | `sv-mock-embedding` |
| `ModelId.version` | set by the test, default `1.0` |
| `ModelId.weightsSha256` | 64 zeros (there are no weights) |
| `dimension()` | set by the test, default 512 |
| `Embedding.values` | L2-normalised float32 vector, defined below |
| `Embedding.inputHash` | `xxh3-128:<32 hex>/mock-preproc-1`: C2 1.1's form `<pcmHash>/<preprocessing version>`, split at the **first** `/`. `preprocessingVersion()` returns `mock-preproc-1` |

`embed(PcmInfo, channels, frames)` uses only `PcmInfo::pcmHash`, the C1 hash text `xxh3-128:<32 hex>` of the canonical PCM. It ignores the PCM itself and the file's `contentHash`. It returns `invalid_input` for an empty or non-hexadecimal PCM hash, and `model_error` only for hashes in the fixture's failure set. `vector(h)`, `plant(h, …)` and `failFor(h)` accept hash text or bare hex for the same item: both are keyed by the hex digits.

Two embeddings are comparable only if their `ModelId` is equal and their preprocessing (after the first `/` of `inputHash`) is equal and not empty. Stream E's index refuses to mix them (tested).

## 3. The vector, exactly

These primitives are used throughout. All integer arithmetic is modulo 2^64.

- **SplitMix64** (Steele, Lea and Flood, 2014). To produce each output: `state += 0x9E3779B97F4A7C15`, then
  `z = state`,
  `z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9`,
  `z = (z ^ (z >> 27)) * 0x94D049BB133111EB`,
  and output `z ^ (z >> 31)`.
  - Reference value: seeded with 0, the first output is `0xE220A8397B1DCDAF` (tested).
- **Uniform:** `(output >> 11) * 2^-53`, an IEEE double in [0, 1).
- **raw_direction(seed, dim):** for each of `dim` components, in index order:
  1. Compute the sum of four consecutive uniforms, accumulated left to right in double, minus 2.0. This is the Irwin–Hall distribution, close to Gaussian.
  2. Normalise: divide each component by `sqrt(sum of squares)`, with the sum accumulated in index order in double. `sqrt` and division are correctly rounded in IEEE-754, so no platform libm function is involved.
- **FNV-1a 64** of a UTF-8 string. Offset basis `0xCBF29CE484222325`, prime `0x100000001B3`. Reference: `fnv1a64("a") = 0xAF63DC4C8601EC8C` (tested).
- **hash_seed(h):** skip a leading `xxh3-128:` if there is one, then read the first 16 hex digits as an unsigned 64-bit integer. Everything after the prefix must be hexadecimal, at least 16 digits.
- **vk** = `fnv1a64("sv-mock-embedding/" + version)`.
- **Domain constants:**

  | Constant | Value |
  |---|---|
  | BASE | `0x53564D4F434B0001` |
  | NOISE | `0x53564D4F434B0002` |
  | FAMILY | `0x53564D4F434B0003` |

**Plant map.** The fixture maps a PCM hash (by its hex digits) to `Plant{base, t, family, spread}`. The defaults are no base, t = 0, no family, spread = 1.

The vector for a PCM hash `H` is built in four steps, all in double:
1. `own(H) = raw_direction(hash_seed(H) ^ BASE ^ vk, dim)`.
2. `base_unit(H)` depends on whether H has a family:
   - With no family, it is `own(H)`.
   - With family `f` and spread `s`, it is `unit(centre_f + s * own(H))`, where `centre_f = raw_direction((f * 0x9E3779B97F4A7C15 mod 2^64) ^ FAMILY ^ vk, dim)`.
3. The final double vector depends on whether `Plant(H).base` is set:
   - If it is empty, the vector is `base_unit(H)`.
   - Otherwise it is `unit(base_unit(B) + t * raw_direction(hash_seed(H) ^ NOISE ^ vk, dim))`, where `B = Plant(H).base`. This is a near neighbour of B, with cosine to B about `1/sqrt(1+t^2)`; t = 0.2 gives 0.98.
4. Each component is cast to float32 (round to nearest).

Two items in the same family with spread `s` have a cosine of about `1/(1+s^2)`: 0.5 for s = 1 (tested).

## 4. Golden values (dim 512, mock model version `1.0`)

Unchanged by the adoption of C2 1.1: the seed is still the first 16 hex digits, so `0123…` and `xxh3-128:0123…` give the same bits (tested in both languages, also through `embed()`).

A C++ port must reproduce these float32 bit patterns exactly. They are asserted in `test_mock_embedding.py`:

| Content hash | Plant | Components 0, 1, 2, 511 (float32 bits) |
|---|---|---|
| `0123456789abcdef0123456789abcdef` | none | `3CA7C94D 3CD8E668 B9994E7D BC139A30` |
| `00112233445566778899aabbccddeeff` | base = the hash above, t = 0.2 | `3D0ED87F 3CF3C935 BB35F3F1 BB67D5D8` |
| `aaaaaaaaaaaaaaaa0000000000000000` | family 3, spread 1.0 | `BD36C9F5 3CD15EAD BC78DF73 3BC03567` |

**Build flags.** The C++ port must build this code without `-ffast-math` or contraction of `a*b+c` into fused multiply-adds (`-ffp-contract=off` for the file). Either could change the last bit.

## 5. How Stream E's tests will use it

- **Recall.** Fixture libraries of a few hundred synthetic samples declare planted pairs and families. Tests assert that "Find Similar" returns the planted neighbour first, and that recall@10 matches a brute-force reference computed in the test.
- **Incremental updates.** Add, remove and re-scan samples, then check that the index and the delta buffer agree with brute force.
- **Model change.** Switching the mock to version `2.0` must mark the old index stale, build a new one, and never mix version-1 and version-2 vectors in one result.
- **Failures.** A hash in the failure set must leave the sample without an embedding, with the error recorded. It must not stop the batch.
- **Speed.** The Python reference takes about 1 ms per 512-d vector on the sandbox (measured during development, not a benchmark), so fixtures of a few thousand items are cheap. The C++ port will be faster.
