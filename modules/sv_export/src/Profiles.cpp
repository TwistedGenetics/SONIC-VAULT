#include "sv/export/Profiles.h"
#include "sv/export/Programs.h"

#include "sv/core/Json.h"

namespace sv::exp {

namespace {
Error bad (const std::string& what) { return { errc::invalidProfile, what }; }
} // namespace

Result<ExportSettings> settingsFromProfile (std::string_view text, const ExportSettings& base, ProfileInfo* info)
{
    json::ParseError pe;
    auto doc = json::parse (text, &pe);
    if (! doc || ! doc->isObject()) return bad ("not a JSON object (offset " + std::to_string (pe.offset) + ": " + pe.message + ")");
    const auto& p = *doc;
    if (p["format"].asString() != "export-profile/1.0") return bad ("unknown profile format '" + p["format"].asString() + "'");
    if (p["id"].asString().empty() || p["version"].asString().empty()) return bad ("profile id and version are required");
    const auto& e = p["export"];
    if (! e.isObject()) return bad ("no export block");

    ExportSettings s = base;
    s.profileId = p["id"].asString();
    s.profileVersion = p["version"].asString();

    TargetFs fsKind;
    if (! parseTargetFs (e["file_system"].asString(), fsKind)) return bad ("unknown file_system '" + e["file_system"].asString() + "'");
    s.rules = NameRules::forFs (fsKind);
    const auto& charset = e["charset"].asString();
    if (charset == "ascii") s.rules.charset = Charset::ascii;
    else if (charset == "unicode") s.rules.charset = Charset::unicode;
    else return bad ("unknown charset '" + charset + "'");
    if (e["max_name_chars"].isNumber()) s.rules.maxNameChars = (std::size_t) e["max_name_chars"].asNumber();
    if (e["char_limit_includes_extension"].isBool()) s.rules.charLimitIncludesExtension = e["char_limit_includes_extension"].asBool();
    if (e["spaces_to_underscores"].isBool()) s.rules.spacesToUnderscores = e["spaces_to_underscores"].asBool();
    if (e["max_path_utf16"].isNumber()) s.rules.maxPathUtf16Units = (std::size_t) e["max_path_utf16"].asNumber();

    const auto& h = e["hierarchy"].asString();
    if (h == "tree") s.hierarchy = Hierarchy::tree;
    else if (h == "flat") s.hierarchy = Hierarchy::flat;
    else if (h == "sections") s.hierarchy = Hierarchy::sections;
    else return bad ("unknown hierarchy '" + h + "'");

    s.fileTemplate = e["file_template"].asString();
    if (auto t = NamingTemplate::parse (s.fileTemplate); ! t) return bad ("file_template: " + t.error().message);

    const auto& manifest = e["manifest"].asString();
    if (manifest == "inside") s.manifest = ManifestPlacement::inside;
    else if (manifest == "beside") s.manifest = ManifestPlacement::beside;
    else if (manifest == "none") s.manifest = ManifestPlacement::none;
    else return bad ("unknown manifest placement '" + manifest + "'");

    s.programFormats.clear();
    for (const auto& f : e["program_formats"].items())
    {
        if (! programFormatFromName (f.asString()))
            return bad ("program format '" + f.asString() + "' is not implemented (sfz, dspreset, xpm)");
        s.programFormats.push_back (f.asString());
    }

    const auto& a = e["audio"];
    if (! a.isObject()) return bad ("no audio block");
    const auto& mode = a["mode"].asString();
    if (mode == "keep") s.audio.mode = AudioTarget::Mode::keepOriginal;
    else if (mode == "convert") s.audio.mode = AudioTarget::Mode::convert;
    else return bad ("unknown audio mode '" + mode + "'");
    s.audio.container = a["container"].asString();
    if (s.audio.container != "wav" && s.audio.container != "aiff" && s.audio.container != "flac") return bad ("unknown container '" + s.audio.container + "'");
    s.audio.acceptedContainers.clear();
    for (const auto& c : a["accepted_containers"].items()) s.audio.acceptedContainers.push_back (c.asString());
    s.audio.sampleRate = a["sample_rate"].asNumber();
    s.audio.bitDepth = (int) a["bit_depth"].asNumber();
    s.audio.floatOutput = a["float"].asBool();
    s.audio.channels = (int) a["channels"].asNumber();
    if (a["dither"].isString()) s.audio.ditherMode = a["dither"].asString();
    if (s.audio.sampleRate < 0 || (s.audio.bitDepth != 0 && s.audio.bitDepth != 16 && s.audio.bitDepth != 24 && s.audio.bitDepth != 32)
        || s.audio.channels < 0 || s.audio.channels > 2)
        return bad ("audio values out of range");

    if (info)
    {
        info->id = s.profileId;
        info->version = s.profileVersion;
        info->name = p["name"].asString();
        info->kind = p["kind"].asString();
        info->status = p["status"].asString();
        info->compatibility = p["compatibility"]["status"].asString();
    }
    return s;
}

} // namespace sv::exp
