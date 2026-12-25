// SV-BETA-009: writes what the name rules decide about every name of tests/unit/NameRulesCorpus.h, one line each
// (name, tab, outcome). Built by hand against a chosen NameParser.cpp; see fixes/SV-BETA-009.md for the command.
#include "../../tests/unit/NameRulesCorpus.h"
#include "sv/core/Json.h"
#include "sv/db/Database.h"
#include <filesystem>

int main()
{
    auto db = sv::db::Database::openInMemory();
    sv::db::migrate (*db, std::filesystem::temp_directory_path());
    sv::db::seedTaxonomy (*db);
    const auto vocab = sv::library::Vocabulary::load (*db);
    std::vector<std::string> synonyms;
    auto st = db->prepare ("SELECT synonyms FROM taxonomy WHERE synonyms IS NOT NULL ORDER BY id");
    while (st.step()) if (auto j = sv::json::parse (st.text (0))) for (auto& s : j->items()) synonyms.push_back (s.asString()[0] == '=' ? s.asString().substr (1) : s.asString());
    for (const auto& n : namerules::corpus (namerules::words (vocab, synonyms))) std::printf ("%s\t%s\n", namerules::key (n).c_str(), namerules::outcome (vocab, n).c_str());
}
