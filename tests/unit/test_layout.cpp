// SV-R17: the inspector's result row with long category names never overlaps the figure on the right.
#include <catch2/catch_test_macros.hpp>
#include "LayoutMath.h"

TEST_CASE ("Evidence result text never runs under the confidence figure (SV-R17)", "[gui][layout]")
{
    namespace L = sv::gui::layout;
    // Widths in points at the result font: from a short name to the longest category names in the
    // taxonomy ("Instrument > Electric piano", "Loops > Construction kit") and longer user names.
    for (float inspector : { 240.0f, 300.0f, 330.0f, 420.0f, 600.0f })
        for (float resultW : { 40.0f, 180.0f, 230.0f, 320.0f, 900.0f })
            for (float figureW : { 0.0f, 34.0f, 48.0f, 120.0f })
            {
                const float width = inspector - 24;             // box padding
                const auto r = L::resultRow (12, width, 62, resultW, figureW);
                INFO ("inspector " << inspector << ", result " << resultW << ", figure " << figureW);
                CHECK (r.result.x >= r.label.right());
                if (figureW > 0) CHECK (r.result.right() <= r.right.x - 10.0f + 0.01f);   // never under the figure
                CHECK (r.right.right() <= 12 + width + 0.01f);
                CHECK (r.scale >= 0.8f);
                CHECK (r.scale <= 1.0f);
                if (resultW * r.scale > r.result.w + 0.5f) CHECK (r.shortened);          // then the text is cut with an ellipsis
            }
    // The case from the owner's screenshot: "Instrument > Electric piano" with "49 %" at the
    // approved inspector width fits by narrowing, not by overlapping.
    const auto owner = L::resultRow (12, 306, 62, 236, 40);
    CHECK (owner.result.right() <= owner.right.x - 10.0f);
    CHECK_FALSE (owner.shortened);
}
