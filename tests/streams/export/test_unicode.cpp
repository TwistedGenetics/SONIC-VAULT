// Unicode normalisation and case folding for file names (architecture §5.4). The reference strings were
// produced by Python's own unicodedata implementation (an independent reference); the analytic cases
// below are written from the Unicode standard by hand.
#include "sv/export/Unicode.h"
#include "TestSupport.h"

#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <sstream>

using namespace sv::exp;

namespace {
std::u32string parseHex (const std::string& field)
{
    std::u32string out;
    std::istringstream in (field);
    std::string tok;
    while (in >> tok) out += (char32_t) std::stoul (tok, nullptr, 16);
    return out;
}

std::string showHex (const std::u32string& s)
{
    std::ostringstream o;
    for (char32_t c : s) o << std::hex << std::uppercase << (unsigned) c << ' ';
    return o.str();
}
} // namespace

TEST_CASE ("NFD, NFC and case folding match the Python unicodedata reference", "[export][unicode]")
{
    const auto file = svtest::sourceDir() / "tests/streams/export/data/unicode_reference.txt";
    std::ifstream in (file);
    REQUIRE (in.good());   // a missing reference is an error, never a pass
    std::size_t checked = 0, nfdLines = 0, nfcLines = 0, foldLines = 0;
    std::vector<std::string> mismatches;
    std::string line;
    while (std::getline (in, line))
    {
        if (line.empty() || line[0] == '#') continue;
        const auto a = line.find (';'), b = line.find (';', a + 1);
        REQUIRE (a != std::string::npos);
        REQUIRE (b != std::string::npos);
        const std::string kind = line.substr (0, a);
        const auto input = parseHex (line.substr (a + 1, b - a - 1));
        const auto expected = parseHex (line.substr (b + 1));
        std::u32string got;
        if (kind == "NFD") { got = unicode::nfd (input); ++nfdLines; }
        else if (kind == "NFC") { got = unicode::nfc (input); ++nfcLines; }
        else if (kind == "FOLD") { got = unicode::caseFold (input); ++foldLines; }
        else FAIL ("unknown kind " << kind);
        ++checked;
        if (got != expected && mismatches.size() < 10)
            mismatches.push_back (kind + " of " + showHex (input) + "gave " + showHex (got) + "expected " + showHex (expected));
    }
    INFO ("checked " << checked << " (NFD " << nfdLines << ", NFC " << nfcLines << ", FOLD " << foldLines << ")");
    for (const auto& m : mismatches) UNSCOPED_INFO (m);
    CHECK (mismatches.empty());
    CHECK (checked > 6000);
    CHECK (nfdLines > 2000);
    CHECK (nfcLines > 2000);
    CHECK (foldLines > 1500);
}

TEST_CASE ("normalisation: hand-written cases from the standard", "[export][unicode]")
{
    CHECK (std::string (unicode::dataVersion()) == "15.1.0");
    // é precomposed and decomposed
    CHECK (unicode::nfc ("e\xCC\x81") == "\xC3\xA9");
    CHECK (unicode::nfd ("\xC3\xA9") == "e\xCC\x81");
    // Singleton: ANGSTROM SIGN U+212B normalises to U+00C5 under NFC
    CHECK (unicode::nfc (std::u32string (U"Å")) == std::u32string (U"Å"));
    // Canonical ordering: dot below (220) sorts before acute (230)
    CHECK (unicode::nfd (std::u32string (U"ạ́")) == std::u32string (U"ạ́"));
    CHECK (unicode::nfc (std::u32string (U"ạ́")) == unicode::nfc (std::u32string (U"ạ́")));
    // Hangul syllable GA = L + V; GAG = LV + T
    CHECK (unicode::nfd (std::u32string (U"가")) == std::u32string (U"가"));
    CHECK (unicode::nfc (std::u32string (U"각")) == std::u32string (U"각"));
    // Blocked composition: a mark of the same class (bridge above, 230) between 'a' and the acute
    CHECK (unicode::nfc (std::u32string (U"a͆́")) == std::u32string (U"a͆́"));
    // q + acute has no precomposed form and stays decomposed
    CHECK (unicode::nfc (std::u32string (U"q́")) == std::u32string (U"q́"));
    // Full case folding: ß → ss, final sigma → σ
    CHECK (unicode::caseFold (std::u32string (U"Straße")) == std::u32string (U"strasse"));
    CHECK (unicode::caseFold (std::u32string (U"Σς")) == std::u32string (U"σσ"));
}

TEST_CASE ("UTF-8 decoding rejects malformed input", "[export][unicode]")
{
    bool valid = true;
    CHECK (unicode::decode ("\xC0\x80", &valid) == std::u32string (U"��"));   // overlong NUL
    CHECK_FALSE (valid);
    CHECK (unicode::decode ("\xED\xA0\x80", &valid).front() == U'�');             // surrogate
    CHECK_FALSE (valid);
    CHECK (unicode::decode ("ab\xE2\x82", &valid) == std::u32string (U"ab��")); // truncated
    CHECK_FALSE (valid);
    CHECK (unicode::decode ("\xF0\x9F\x98\x80", &valid) == std::u32string (U"\U0001F600"));
    CHECK (valid);
    CHECK (unicode::utf16Units (U"\U0001F600a") == 3);
    CHECK (unicode::utf8Bytes (U"\U0001F600aé") == 7);
    CHECK (unicode::encode (unicode::decode ("K\xC3\xB6ln")) == "K\xC3\xB6ln");
}

TEST_CASE ("ASCII transliteration for devices", "[export][unicode]")
{
    CHECK (unicode::toAscii ("Caf\xC3\xA9 D\xC3\xA9j\xC3\xA0 Vu") == "Cafe Deja Vu");
    CHECK (unicode::toAscii ("Stra\xC3\x9F" "e") == "Strasse");
    CHECK (unicode::toAscii ("\xC3\x86ther \xC3\x98resund") == "AEther Oresund");
    CHECK (unicode::toAscii ("C\xE2\x99\xAF minor") == "C# minor");
    CHECK (unicode::toAscii ("\xE6\x97\xA5\xE6\x9C\xAC") == "__");                       // CJK → replacement
    CHECK (unicode::toAscii ("e\xCC\x81") == "e");                                        // decomposed input
}
