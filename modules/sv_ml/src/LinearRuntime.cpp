// Dummy inference runtime for tests (Stream D). See LinearRuntime.h.
#include "sv/ml/testing/LinearRuntime.h"
#include "sv/core/Hash.h"
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

namespace sv::ml::testing {

namespace {
constexpr char magic[8] = { 'S', 'V', 'L', 'I', 'N', 'E', 'A', 'R' };

void putU32 (std::vector<unsigned char>& b, std::uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back ((unsigned char) (v >> (8 * i))); }
void putF32 (std::vector<unsigned char>& b, float f) { std::uint32_t u; std::memcpy (&u, &f, 4); putU32 (b, u); }
std::uint32_t getU32 (const unsigned char* p) { return (std::uint32_t) p[0] | ((std::uint32_t) p[1] << 8) | ((std::uint32_t) p[2] << 16) | ((std::uint32_t) p[3] << 24); }
float getF32 (const unsigned char* p) { const std::uint32_t u = getU32 (p); float f; std::memcpy (&f, &u, 4); return f; }

class LinearSession final : public InferenceSession
{
public:
    LinearSession (int inputs, int outputs, std::vector<float> weights, std::vector<float> bias)
        : n (inputs), m (outputs), w (std::move (weights)), b (std::move (bias)) {}
    RuntimeInfo info() const override { return { "sv-test-linear/1", "cpu", "fp32" }; }
    std::vector<TensorSpec> inputs() const override { return { { "x", { -1, n }, "f32" } }; }
    std::vector<TensorSpec> outputs() const override { return { { "y", { -1, m }, "f32" } }; }
    Result<std::vector<Tensor>> run (const std::vector<Tensor>& in, const CancelToken& cancel) override
    {
        using R = Result<std::vector<Tensor>>;
        if (cancel.cancelled()) return R::failure ("cancelled", "cancelled before the batch");
        if (in.size() != 1) return R::failure ("invalid_input", "one input tensor expected");
        const Tensor& x = in[0];
        std::int64_t batch = 0;
        if (x.shape.size() == 1 && x.shape[0] == n) batch = 1;
        else if (x.shape.size() == 2 && x.shape[1] == n && x.shape[0] >= 1) batch = x.shape[0];
        else return R::failure ("invalid_input", "input shape must be {" + std::to_string (n) + "} or {batch, " + std::to_string (n) + "}");
        if ((std::int64_t) x.values.size() != batch * n) return R::failure ("invalid_input", "value count does not match the shape");
        for (float v : x.values)
            if (! std::isfinite (v)) return R::failure ("invalid_input", "non-finite input value");
        Tensor y;
        y.shape = x.shape.size() == 1 ? std::vector<std::int64_t> { m } : std::vector<std::int64_t> { batch, m };
        y.values.resize ((std::size_t) (batch * m));
        for (std::int64_t r = 0; r < batch; ++r)
            for (int o = 0; o < m; ++o)
            {
                double s = b[(std::size_t) o];
                for (int i = 0; i < n; ++i) s += (double) w[(std::size_t) (o * n + i)] * (double) x.values[(std::size_t) (r * n + i)];
                y.values[(std::size_t) (r * m + o)] = (float) s;
            }
        return std::vector<Tensor> { std::move (y) };
    }
private:
    int n, m;
    std::vector<float> w, b;
};
} // namespace

std::vector<unsigned char> encodeLinearModel (int inputs, int outputs, const std::vector<float>& weights, const std::vector<float>& bias)
{
    std::vector<unsigned char> out (magic, magic + 8);
    putU32 (out, (std::uint32_t) inputs);
    putU32 (out, (std::uint32_t) outputs);
    for (float f : weights) putF32 (out, f);
    for (float f : bias) putF32 (out, f);
    return out;
}

Result<std::unique_ptr<InferenceSession>> LinearRuntime::open (const VerifiedModel& model, const SessionOptions&)
{
    using R = Result<std::unique_ptr<InferenceSession>>;
    const auto& mf = model.manifest();
    if (! supportsFormat (mf.runtime.format)) return R::failure ("unsupported_format", "format '" + mf.runtime.format + "' is not " + linearFormat);
    if (mf.files.size() != 1) return R::failure ("model_error", "a linear model is one file");
    std::ifstream in (model.file (mf.files[0].path), std::ios::binary);
    std::vector<unsigned char> bytes ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    // The bytes loaded must be the bytes verified.
    Sha256 h;
    h.update (bytes.data(), bytes.size());
    const auto d = h.digest();
    if (toHex (d.data(), d.size()) != mf.files[0].sha256) return R::failure ("model_error", "the file changed after verification");
    if (bytes.size() < 16 || std::memcmp (bytes.data(), magic, 8) != 0) return R::failure ("model_error", "not an SVLINEAR file");
    const auto n = (std::int64_t) getU32 (&bytes[8]), m = (std::int64_t) getU32 (&bytes[12]);
    if (n < 1 || m < 1 || n > 65536 || m > 65536 || (std::int64_t) bytes.size() != 16 + 4 * (n * m + m)) return R::failure ("model_error", "inconsistent dimensions");
    std::vector<float> w ((std::size_t) (n * m)), b ((std::size_t) m);
    for (std::size_t i = 0; i < w.size(); ++i) w[i] = getF32 (&bytes[16 + 4 * i]);
    for (std::size_t i = 0; i < b.size(); ++i) b[i] = getF32 (&bytes[16 + 4 * (w.size() + i)]);
    if (mf.output.dims != 0 && mf.output.dims != m) return R::failure ("model_error", "output.dims does not match the file");
    return std::unique_ptr<InferenceSession> (std::make_unique<LinearSession> ((int) n, (int) m, std::move (w), std::move (b)));
}

} // namespace sv::ml::testing
