#include "sv/export/Errors.h"

#include <map>

namespace sv::exp {

namespace {
const std::map<std::string, const char*>& table()
{
    static const std::map<std::string, const char*> words = {
        { "invalid_template", "the file name template cannot be used" },
        { "missing_value", "the file name template needs a value this sample does not have" },
        { "name_collision", "its name is already used in the pack" },
        { "path_too_long", "its path is too long for the target" },
        { "invalid_plan", "the plan has errors" },
        { "destination_inside_library", "the destination is inside a library" },
        { "library_inside_destination", "a library is inside the destination" },
        { "destination_exists", "something of that name is already there" },
        { "confirmation_stale", "the existing pack changed after you confirmed replacing it" },
        { "destination_missing", "the destination folder is not there" },
        { "not_enough_space", "there is not enough space at the destination" },
        { "permission_denied", "the system does not allow access to it" },
        { "disk_full", "the disk is full" },
        { "io_error", "the disk reported a problem" },
        { "source_missing", "the source file is missing" },
        { "source_changed", "the source file's audio has changed" },
        { "render_failed", "the sound could not be rendered" },
        { "render_unavailable", "this sound cannot be rendered here" },
        { "cancelled", "the export was stopped" },
        { "zip_limit", "it is too large for a ZIP" },
        { "invalid_profile", "the device profile cannot be used" },
        { "invalid_configuration", "the folders for rendered files cannot be used" },
        { "not_found", "it is no longer in the library" },
        { "invalid_argument", "it was asked for with a value that cannot be used" },
        { "render_mismatch", "the rendered file is not the one expected" },
        { "inside_library", "the folder for rendered files is inside a library" },
        { "recipe_unavailable", "its saved edit cannot be read" },
        { "name_not_accepted", "the destination does not take its name" },
        { "commit_not_flushed", "the disk did not confirm that the pack is stored" },
        { "nothing_written", "no file could be written" },
        { "case_probe_failed", "how the destination compares names could not be found out" },
        { "read_range", "the source file is shorter than expected" },
        { "read_error", "the source file cannot be read" },
        { "source_unreadable", "the source file cannot be read" },
        { "source_mismatch", "the source file is not the one the edit was made on" },
        { "source_too_long", "the source file is too long" },
        { "too_long", "the source file is too long" },
        { "empty", "the source file is empty" },
        { "truncated", "the source file is cut short" },
        { "bad_header", "the source file is damaged" },
        { "bad_format", "the source file is damaged" },
        { "not_audio", "the source file is not audio" },
        { "codec_unsupported", "the source file has a compression that cannot be read" },
        { "decode_error", "the source file cannot be decoded" },
        { "cloud_placeholder", "the source file is in the cloud and not on this computer" },
        { "unsupported_stage", "the edit uses a stage that cannot be rendered yet" },
        { "unsupported_algorithm", "the edit was made with a method this version does not have" },
        { "unsupported_settings", "it cannot be converted to this format" },
        { "unsupported_operation", "this version cannot do that with this sound" },
        { "render_version_mismatch", "the edit was made with another version of the renderer" },
        { "invalid_recipe", "its saved edit is not valid" },
        { "invalid_effect", "an effect of the edit has a setting that cannot be used" },
        { "channel_mode_mismatch", "the edit does not fit the number of channels" },
        { "polarity_mismatch", "the edit does not fit the number of channels" },
        { "empty_output", "the edit leaves no sound" },
        { "fade_too_long", "a fade is longer than the sound" },
        { "loop_crossfade_undefined", "the loop's crossfade does not work with this loop" },
        { "loop_crossfade_no_room", "the loop's crossfade is too long" },
        { "akai_cycle_missing", "the time stretch has no cycle length" },
        { "time_ratio_out_of_range", "the time stretch is outside a quarter to four times the length" },
        { "loop_crossfade_curve_missing", "the loop's crossfade has no curve" },
        { "normalise_target_missing", "the edit normalises without a level" },
        { "loudness_too_short", "the sound is too short for a loudness measurement" },
        { "slice_recipe_version", "a slice that a marker points to cannot use break to tempo by slices; save it as a new sample" },
        { "slice_unreadable", "the slice's edit in the library cannot be read by this version, so it is left as it is" },
        { "recipe_damaged", "the library holds a damaged copy of this edit" },
        { "recipe_version_off", "break to tempo by slices is not switched on in this version" },
        { "slices_combination", "break to tempo by slices does not work together with another setting of the edit yet" },
        { "slices_none", "there are no slice markers inside the sound" },
        { "slices_too_many", "there are too many slices" },
        { "slices_start", "the first slice does not start where the sound starts" },
        { "slices_order", "the slices are not in order" },
        { "slices_outside", "a slice lies outside the sound" },
        { "slices_ratio", "the new tempo is too far from the old one" },
        { "slices_too_close", "two slice markers are too close together" },
        { "slices_short", "a slice is too short to fade out before a gap: it needs at least 25 ms" },
        { "slices_attack", "a slice is too short for this tempo: its fade would reach into its first 10 ms" },
        { "slices_format", "the slices do not fit the sound" },
        { "too_large_for_wav", "it is too large for a WAV file" },
        { "write_failed", "the file could not be written" },
        { "output_directory_missing", "the folder for the rendered file is not there" },
        { "output_in_library", "the folder for the rendered file is inside a library" },
        { "output_next_to_source", "the folder for the rendered file is the source's own" },
        { "database_error", "the library database reported a problem" },
        { "internal_error", "something went wrong inside the app" },
    };
    return words;
}
} // namespace

std::string errorInWords (const std::string& code)
{
    const auto it = table().find (code);
    return it == table().end() ? std::string() : std::string (it->second);
}

std::vector<std::string> codesWithWords()
{
    std::vector<std::string> v;
    for (const auto& [code, words] : table()) v.push_back (code);
    return v;
}

std::string errorText (const std::string& code, const std::string& detail)
{
    const auto words = errorInWords (code);
    if (words.empty()) return detail.empty() ? code : detail;      // never without a reason
    if (code == "fade_too_long") return words;                      // the rest is frames: in the manifest and the report
    std::string d = detail;
    if (d.rfind ("missing: ", 0) == 0) d.erase (0, 9);              // the words say it
    return d.empty() ? words : words + ": " + d;
}

} // namespace sv::exp
