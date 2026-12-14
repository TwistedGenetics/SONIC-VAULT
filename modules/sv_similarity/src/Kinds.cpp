#include "sv/similarity/Kinds.h"

namespace sv::similarity {

std::optional<SameSoundKind> classifyPair (const PairEvidence& e)
{
    if (e.contentA && e.contentB && *e.contentA == *e.contentB)
        return SameSoundKind::exactFile;
    if (e.audioA && e.audioB && *e.audioA == *e.audioB)
        return SameSoundKind::audioIdentical;
    if (e.fingerprintScore && *e.fingerprintScore >= e.nearThreshold)
        return SameSoundKind::nearDuplicate;
    if (e.embeddingCosine && *e.embeddingCosine >= e.similarThreshold)
        return SameSoundKind::musicallySimilar;
    return std::nullopt;
}

const char* duplicateGroupKind (SameSoundKind k) noexcept
{
    switch (k)
    {
        case SameSoundKind::exactFile: return "exact";
        case SameSoundKind::audioIdentical: return "audio";
        case SameSoundKind::nearDuplicate: return "near";
        case SameSoundKind::musicallySimilar: break;
    }
    return nullptr;
}

const char* proposedLabel (SameSoundKind k) noexcept
{
    switch (k)
    {
        case SameSoundKind::exactFile: return "Identical file";
        case SameSoundKind::audioIdentical: return "Same audio";
        case SameSoundKind::nearDuplicate: return "Near duplicate";
        case SameSoundKind::musicallySimilar: return "Similar sound";
    }
    return "";
}

} // namespace sv::similarity
