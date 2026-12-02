#pragma once
// Export jobs and items as rows of the existing schema-1 tables export_jobs and export_items (architecture
// §11). No schema change and no database access here: these are the values; the lead's adapter in the
// controller layer writes them through sv_db (short transactions, no file I/O inside them, SV-R26).
//   start:    insert export_jobs (state 'running') and every export_items row ('pending') in one transaction
//   progress: update finished items in small batches (state, error, output hash and bytes)
//   end:      update the job (state, finished_at, report_json)
//   start-up: jobs still 'running' were interrupted: mark them 'failed' ("interrupted") and run
//             cleanUpStaging on their destination folders
// Programs written with an export (SFZ, Decent Sampler) are recorded in report_json and in the manifest;
// export_items holds audio items only.
#include "sv/export/Exporter.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sv::exp {

struct ExportJobRow
{
    std::string uuid;
    std::optional<std::int64_t> sourceNodeId;
    std::string destinationPath;          // the destination folder (UTF-8)
    std::string settingsJson;             // json_valid
    std::string state;                    // pending, running, cancelled, completed, completed_with_errors, failed
    std::optional<std::string> startedAt, finishedAt;
    std::optional<std::string> reportJson;
};

struct ExportItemRow
{
    std::string itemKind;                 // original, virtual
    std::optional<std::int64_t> sampleId, virtualId;
    std::optional<std::vector<std::uint8_t>> recipeHash;   // 32 bytes
    std::string method;                   // copy, render
    std::string outputRelPath;            // relative to the export root; empty for items never placed
    std::string state;                    // pending, done, skipped, failed, cancelled
    std::optional<std::string> errorCode, errorDetail;
    std::optional<std::vector<std::uint8_t>> outputHash;   // SHA-256, 32 bytes
    std::optional<std::int64_t> outputBytes;
};

/** The settings as stored in export_jobs.settings_json (also what a re-export needs). */
std::string exportSettingsJson (const ExportSettings&, TargetKind);
/** The report as stored in export_jobs.report_json. */
std::string exportReportJson (const ExportPlan&, const ExportReport&);

ExportJobRow jobRowAtStart (const ExportPlan&, const ExportRequest&, std::optional<std::int64_t> sourceNodeId, const std::string& startedAt);
void finishJobRow (ExportJobRow&, const ExportPlan&, const ExportReport&, const std::string& finishedAt);
std::vector<ExportItemRow> itemRowsAtStart (const ExportPlan&);
std::vector<ExportItemRow> itemRowsAtEnd (const ExportPlan&, const ExportReport&);

/** Hex to bytes; nullopt unless exactly `bytes` bytes of valid hex. */
std::optional<std::vector<std::uint8_t>> hexBytes (const std::string& hex, std::size_t bytes);

} // namespace sv::exp
