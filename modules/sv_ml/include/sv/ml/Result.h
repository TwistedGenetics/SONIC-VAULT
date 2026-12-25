#pragma once
// sv_ml uses the shared result type of sv_core (sv::Result, sv::Error: a stable `code` and a `message`).
// These aliases keep the sv::ml spellings used by the sv_ml interfaces; they are the same types, so a
// Result<T> from sv_ml is an sv::Result<T> everywhere. Stream D, phase-4/ai-dsp.
#include "sv/core/Result.h"

namespace sv::ml {

using Error = sv::Error;
template <typename T>
using Result = sv::Result<T>;

} // namespace sv::ml
