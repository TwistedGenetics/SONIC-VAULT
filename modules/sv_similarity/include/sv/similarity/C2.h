#pragma once
// Contract C2 (embedding/1.1) as sv_similarity uses it: aliases of the lead's sv_contracts types and
// sv_core's Result. This is the only file that names the contract's namespace, so a later contract
// version is again a change to this one file.
//
// What 1.1 means here:
// - inputHash is "<pcmHash>/<preprocessing version>", split at the FIRST '/' (a preprocessing version may
//   itself contain '/' or '+'); pcmHash is C1 hash text, "xxh3-128:" + 32 hex digits.
// - Vectors are compared only when comparable(): the same ModelId and the same non-empty preprocessing.
// - Embeddings are stored and indexed per distinct pcmHash (sample_files.audio_hash), not per sample
//   (lead decision, 2 December 2026); results are expanded to the samples that share the audio when shown.
#include "sv/contracts/Embedding.h"
#include "sv/contracts/PcmAccess.h"
#include "sv/core/Result.h"

namespace sv::similarity::c2 {

inline constexpr const char* contractVersion = sv::contracts::embeddingContractVersion;

using Error = sv::Error;
template <typename T>
using Result = sv::Result<T>;
using PcmInfo = sv::contracts::PcmInfo;
using ModelId = sv::contracts::ModelId;
using Embedding = sv::contracts::Embedding;
using EmbeddingProvider = sv::contracts::EmbeddingProvider;

using sv::contracts::comparable;
using sv::contracts::hashHexOf;
using sv::contracts::hashText;
using sv::contracts::inputHashSource;
using sv::contracts::isHashText;
using sv::contracts::makeInputHash;
using sv::contracts::preprocessingOf;

} // namespace sv::similarity::c2
