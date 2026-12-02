#pragma once
// Access to files embedded at build time by cmake/SvEmbed.cmake.
#include <cstddef>
#include <string_view>

#define SV_DECLARE_EMBEDDED(ns)                                                         \
    namespace sv::embedded::ns {                                                        \
    struct File { const char* name; const unsigned char* data; std::size_t size; };     \
    const File* find (std::string_view name);                                           \
    const File* all();                                                                  \
    inline std::string_view text (std::string_view name)                                \
    {                                                                                   \
        const File* f = find (name);                                                    \
        return f ? std::string_view (reinterpret_cast<const char*> (f->data), f->size)  \
                 : std::string_view();                                                  \
    }                                                                                   \
    }
