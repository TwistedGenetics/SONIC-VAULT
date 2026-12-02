#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace sv::log {
enum class Level { debug, info, warning, error };
void setFile (const std::filesystem::path& file);   // optional; stderr is always written
void setMinimumLevel (Level l);
void write (Level l, std::string_view message);
inline void info (std::string_view m)    { write (Level::info, m); }
inline void warning (std::string_view m) { write (Level::warning, m); }
inline void error (std::string_view m)   { write (Level::error, m); }
inline void debug (std::string_view m)   { write (Level::debug, m); }
}
