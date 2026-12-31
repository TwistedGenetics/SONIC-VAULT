// D-73 (SV-ENG-053): a program linked with the app's own list of libraries, in the app's order (read from app/CMakeLists.txt), so that the linker
// takes the copy of r8brain the app gets. The app's Main uses the audition loader before the renderer; so does this. Test program, never shipped.
#include "../../../app/AkaiChainCheck.h"
#include "sv/core/Util.h"
#include "sv/engine/Audition.h"

int main (int argc, char** v)
{
    if (argc != 2) return 2;
    sv::engine::ClipLoader loader (1);
    if (sv::engine::resampleInterleaved (std::vector<float> (64, 0.5f), 1, 44100, 48000).size() != 70) return 2;
    return sv::akaichain::run (sv::utf8ToPath (v[1]));
}
