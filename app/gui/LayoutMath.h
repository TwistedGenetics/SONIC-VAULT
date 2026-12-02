#pragma once
// Layout arithmetic that must hold for any text (SV-R17): kept free of JUCE so the unit tests can
// check it with long category names at every inspector width.
#include <algorithm>

namespace sv::gui::layout {

struct Span
{
    float x = 0, w = 0;
    float right() const { return x + w; }
};

/** An evidence box's result row: a label on the left, the result text, and a figure on the right
    ("49 %"). The result never runs under the figure: it gets the space between them, is narrowed
    down to `minScale` if needed, and is shortened with an ellipsis beyond that. */
struct ResultRow
{
    Span label, result, right;
    float scale = 1.0f;     // horizontal scale applied to the result text
    bool shortened = false; // the text did not fit even at minScale
};

inline ResultRow resultRow (float x, float width, float labelWidth, float resultTextWidth, float rightTextWidth,
                            float gap = 10.0f, float minScale = 0.8f)
{
    ResultRow r;
    r.label = { x, std::min (labelWidth, width) };
    const float rightW = std::min (rightTextWidth, std::max (0.0f, width - r.label.w));
    r.right = { x + width - rightW, rightW };
    const float start = r.label.right();
    const float end = rightW > 0 ? r.right.x - gap : x + width;
    r.result = { start, std::max (0.0f, end - start) };
    if (resultTextWidth > r.result.w && resultTextWidth > 0)
    {
        r.scale = std::max (minScale, r.result.w / resultTextWidth);
        r.shortened = resultTextWidth * r.scale > r.result.w + 0.5f;
    }
    return r;
}

} // namespace sv::gui::layout
