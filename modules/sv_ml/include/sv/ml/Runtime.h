#pragma once
// Local inference interface (docs/research/ai-dsp/ARCHITECTURE.md section 3). Stream D, phase-4/ai-dsp.
//
// A session is opened only from a model the registry has verified (Registry.h: VerifiedModel), never from a
// path. No inference runtime is linked into sv_ml yet: ONNX Runtime with the CoreML execution provider is
// the proposal (ADR-0005) and waits for its dependency and licence register rows. Tests use the dummy
// runtime in testing/LinearRuntime.h.
// Sessions run in the analysis worker (ADR-0006): never on the audio thread or the message thread.
#include "sv/ml/Result.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sv::ml {

class VerifiedModel;

/** Cooperative cancellation between batches. */
class CancelToken
{
public:
    void cancel() { flag.store (true, std::memory_order_relaxed); }
    bool cancelled() const { return flag.load (std::memory_order_relaxed); }
private:
    std::atomic<bool> flag { false };
};

struct TensorSpec
{
    std::string name;
    std::vector<std::int64_t> shape;   // -1 = dynamic
    std::string dtype;                 // "f32" (the only one so far)
};

/** What produced an output: recorded in the provenance evidence of every value (ARCHITECTURE.md 9). */
struct RuntimeInfo
{
    std::string runtime;               // e.g. "onnxruntime/1.xx", "sv-test-linear/1"
    std::string executionProvider;     // "cpu", "coreml:ane", "coreml:gpu", ...
    std::string precision;             // "fp32", "fp16"
};

struct SessionOptions
{
    std::string preferredProvider = "cpu";
    int threads = 1;
};

struct Tensor
{
    std::vector<std::int64_t> shape;
    std::vector<float> values;         // row-major
};

class InferenceSession
{
public:
    virtual ~InferenceSession() = default;
    virtual RuntimeInfo info() const = 0;
    virtual std::vector<TensorSpec> inputs() const = 0;
    virtual std::vector<TensorSpec> outputs() const = 0;
    /** Runs one batch. Errors: invalid_input (shape, count or non-finite values), cancelled, model_error. */
    virtual Result<std::vector<Tensor>> run (const std::vector<Tensor>& inputs, const CancelToken& cancel) = 0;
};

/** A runtime that can open sessions for some model formats (manifest "runtime.format"). */
class InferenceRuntime
{
public:
    virtual ~InferenceRuntime() = default;
    virtual std::string name() const = 0;
    virtual bool supportsFormat (const std::string& format) const = 0;
    /** Errors: unsupported_format, model_error. */
    virtual Result<std::unique_ptr<InferenceSession>> open (const VerifiedModel& model, const SessionOptions& options) = 0;
};

} // namespace sv::ml
