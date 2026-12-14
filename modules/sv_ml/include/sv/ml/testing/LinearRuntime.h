#pragma once
// Dummy inference runtime for tests (Stream D). FOR TESTS ONLY: it stands in for a real runtime (ONNX Runtime
// proposed, not linked) so the registry -> verified model -> session path can be tested without any real
// model. Format "sv-test-linear": one file of
//     8 bytes "SVLINEAR", uint32 LE inputs N, uint32 LE outputs M, M x N float32 LE weights (row-major),
//     M float32 LE biases
// and a session computing y = W x + b for inputs of shape {N} or {batch, N}.
// open() hashes the bytes it loads and compares them with the manifest, so the bytes run are the bytes
// verified (no gap between checking and loading).
#include "sv/ml/Registry.h"
#include "sv/ml/Runtime.h"
#include <vector>

namespace sv::ml::testing {

inline constexpr const char* linearFormat = "sv-test-linear";

/** Serialises a linear model in the format above. */
std::vector<unsigned char> encodeLinearModel (int inputs, int outputs, const std::vector<float>& weights, const std::vector<float>& bias);

class LinearRuntime final : public InferenceRuntime
{
public:
    std::string name() const override { return "sv-test-linear/1"; }
    bool supportsFormat (const std::string& format) const override { return format == linearFormat; }
    Result<std::unique_ptr<InferenceSession>> open (const VerifiedModel& model, const SessionOptions& options) override;
};

} // namespace sv::ml::testing
