#include "sv/core/Log.h"
#include "sv/core/Util.h"
#include <cstdio>
#include <fstream>
#include <mutex>

namespace sv::log {
namespace { std::mutex m; std::ofstream file; Level minimum = Level::info; }
void setFile (const std::filesystem::path& f) { std::lock_guard<std::mutex> l (m); file.open (f, std::ios::app); }
void setMinimumLevel (Level l) { std::lock_guard<std::mutex> g (m); minimum = l; }
void write (Level l, std::string_view msg)
{
    static const char* names[] = { "debug", "info", "warning", "error" };
    std::lock_guard<std::mutex> g (m);
    if (l < minimum) return;
    const std::string line = nowIso() + " [" + names[(int) l] + "] " + std::string (msg) + "\n";
    std::fputs (line.c_str(), stderr);
    if (file.is_open()) { file << line; file.flush(); }
}
}
