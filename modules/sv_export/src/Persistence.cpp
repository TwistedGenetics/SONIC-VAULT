#include "sv/export/Persistence.h"

#include "sv/core/Json.h"
#include "sv/core/Util.h"

namespace sv::exp {

std::optional<std::vector<std::uint8_t>> hexBytes (const std::string& hex, std::size_t bytes)
{
    if (hex.size() != bytes * 2) return std::nullopt;
    auto nibble = [] (char c) -> int
    {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::vector<std::uint8_t> out (bytes);
    for (std::size_t i = 0; i < bytes; ++i)
    {
        const int hi = nibble (hex[2 * i]), lo = nibble (hex[2 * i + 1]);
        if (hi < 0 || lo < 0) return std::nullopt;
        out[i] = (std::uint8_t) (hi * 16 + lo);
    }
    return out;
}

std::string exportSettingsJson (const ExportSettings& s, TargetKind kind)
{
    using json::Value;
    Value v = Value::object();
    v.set ("format", "export-settings/1");
    v.set ("target", kind == TargetKind::zip ? "zip" : "folder");
    Value pack = Value::object();
    pack.set ("name", s.pack.name);
    pack.set ("short_name", s.pack.shortName);
    pack.set ("manufacturer", s.pack.manufacturer);
    pack.set ("version", s.pack.version);
    pack.set ("description", s.pack.description);
    pack.set ("genre", s.pack.genre);
    v.set ("pack", std::move (pack));
    v.set ("naming", namingTemplateVersion);
    v.set ("template", s.fileTemplate);
    Value rules = Value::object();
    rules.set ("file_system", targetFsName (s.rules.fs));
    rules.set ("charset", s.rules.charset == Charset::ascii ? "ascii" : "unicode");
    rules.set ("max_name_chars", (std::int64_t) s.rules.maxNameChars);
    rules.set ("char_limit_includes_extension", s.rules.charLimitIncludesExtension);
    rules.set ("spaces_to_underscores", s.rules.spacesToUnderscores);
    rules.set ("max_path_utf16", (std::int64_t) s.rules.maxPathUtf16Units);
    v.set ("rules", std::move (rules));
    v.set ("note_naming", s.templateOptions.noteNaming == sv::NoteNaming::c3IsMiddleC ? "C3" : "C4");
    v.set ("accidental", s.templateOptions.accidental == Accidental::flat ? "flat" : s.templateOptions.accidental == Accidental::sharpS ? "s" : "#");
    v.set ("hierarchy", hierarchyName (s.hierarchy));
    v.set ("keep_empty_folders", s.keepEmptyFolders);
    v.set ("collisions", collisionPolicyName (s.collisions));
    v.set ("collision_separator", s.collisionSeparator);
    v.set ("strict_template", s.strictTemplate);
    v.set ("manifest", manifestPlacementName (s.manifest));
    Value programs = Value::array();
    for (const auto& f : s.programFormats) programs.push (f);
    v.set ("program_formats", std::move (programs));
    if (s.identicalOnce && s.hierarchy == Hierarchy::flat) v.set ("identical_once", true);
    Value audio = Value::object();
    audio.set ("mode", s.audio.mode == AudioTarget::Mode::convert ? "convert" : "keep");
    audio.set ("container", s.audio.container);
    audio.set ("sample_rate", s.audio.sampleRate);
    audio.set ("bit_depth", s.audio.bitDepth);
    audio.set ("float", s.audio.floatOutput);
    audio.set ("channels", s.audio.channels);
    audio.set ("dither", s.audio.ditherMode);
    v.set ("audio", std::move (audio));
    Value profile = Value::object();
    profile.set ("id", s.profileId);
    profile.set ("version", s.profileVersion);
    v.set ("profile", std::move (profile));
    return json::write (v);
}

std::string exportReportJson (const ExportPlan& plan, const ExportReport& r)
{
    using json::Value;
    Value v = Value::object();
    v.set ("format", "export-report/1");
    v.set ("state", jobStateName (r.state));
    v.set ("target", pathToUtf8 (r.target));
    if (! isNone (r.destinationError))
    {
        Value e = Value::object();
        e.set ("code", r.destinationError.code);
        e.set ("detail", r.destinationError.message);
        v.set ("destination_error", std::move (e));
    }
    if (! r.leftover.empty()) v.set ("leftover", pathToUtf8 (r.leftover));
    Value summary = Value::object();
    for (auto s : { ItemState::done, ItemState::skipped, ItemState::failed, ItemState::cancelled, ItemState::pending })
        summary.set (itemStateName (s), (std::int64_t) r.count (s));
    v.set ("items", std::move (summary));
    Value fileNotes = Value::array();
    for (const auto& p : plan.items)
        if (p.index < r.items.size())
            for (const auto& n : r.items[p.index].notes)
            {
                Value x = Value::object();
                x.set ("path", p.relativePath);
                x.set ("note", n);
                fileNotes.push (std::move (x));
            }
    if (! fileNotes.items().empty()) v.set ("file_notes", std::move (fileNotes));
    Value programs = Value::array();
    for (const auto& x : r.extraFiles)
    {
        Value p = Value::object();
        p.set ("path", x.relativePath);
        p.set ("kind", x.kind);
        p.set ("zones", (std::int64_t) x.zones);
        p.set ("output_sha256", x.outputSha256);
        programs.push (std::move (p));
    }
    v.set ("programs", std::move (programs));
    Value issues = Value::array();
    for (const auto& i : plan.issues)
    {
        Value p = Value::object();
        p.set ("severity", i.severity == PlanIssue::Severity::error ? "error" : "warning");
        p.set ("code", i.code);
        p.set ("detail", i.detail);
        issues.push (std::move (p));
    }
    v.set ("plan_issues", std::move (issues));
    return json::write (v);
}

ExportJobRow jobRowAtStart (const ExportPlan& plan, const ExportRequest& req, std::optional<std::int64_t> sourceNodeId, const std::string& startedAt)
{
    ExportJobRow j;
    j.uuid = req.jobId;
    j.sourceNodeId = sourceNodeId;
    j.destinationPath = pathToUtf8 (req.destinationParent);
    j.settingsJson = exportSettingsJson (plan.settings, req.kind);
    j.state = "running";
    j.startedAt = startedAt;
    return j;
}

void finishJobRow (ExportJobRow& j, const ExportPlan& plan, const ExportReport& r, const std::string& finishedAt)
{
    j.state = jobStateName (r.state);
    j.finishedAt = finishedAt;
    j.reportJson = exportReportJson (plan, r);
}

namespace {
ExportItemRow baseRow (const PlannedItem& p)
{
    ExportItemRow row;
    const bool isVirtual = p.info.ref.kind == ItemRef::Kind::virtualSample;
    row.itemKind = isVirtual ? "virtual" : "original";
    if (p.info.unsavedOf) row.sampleId = *p.info.unsavedOf;       // not in the library: its original and its recipe's hash say what it was
    else if (isVirtual) row.virtualId = p.info.ref.id;
    else row.sampleId = p.info.ref.id;
    if (isVirtual) row.recipeHash = hexBytes (p.info.recipeHash, 32);
    row.method = p.method == PlannedItem::Method::render ? "render" : "copy";
    row.outputRelPath = p.relativePath;
    row.state = "pending";
    return row;
}
} // namespace

std::vector<ExportItemRow> itemRowsAtStart (const ExportPlan& plan)
{
    std::vector<ExportItemRow> rows;
    for (const auto& p : plan.items) rows.push_back (baseRow (p));
    return rows;
}

std::vector<ExportItemRow> itemRowsAtEnd (const ExportPlan& plan, const ExportReport& r)
{
    std::vector<ExportItemRow> rows;
    for (const auto& p : plan.items)
    {
        auto row = baseRow (p);
        if (p.index < r.items.size())
        {
            const auto& o = r.items[p.index];
            row.state = itemStateName (o.state);
            if (! o.code.empty()) row.errorCode = o.code;
            if (! o.detail.empty()) row.errorDetail = o.detail;
            if (o.state == ItemState::done)
            {
                row.outputHash = hexBytes (o.outputSha256, 32);
                row.outputBytes = (std::int64_t) o.outputBytes;
            }
        }
        rows.push_back (std::move (row));
    }
    return rows;
}

} // namespace sv::exp
