#include <catch2/catch_test_macros.hpp>
#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "sv/core/SpscQueue.h"
#include "sv/core/Realtime.h"
#include "sv/core/Util.h"
#include <set>
#include <string>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>

TEST_CASE ("SHA-256 matches FIPS 180-4 test vectors", "[core][hash]")
{
    CHECK (sv::sha256Hex ("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK (sv::sha256Hex ("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK (sv::sha256Hex ("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")
           == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    sv::Sha256 h;
    const std::string chunk (1000, 'a');
    for (int i = 0; i < 1000; ++i) h.update (chunk.data(), chunk.size());
    const auto d = h.digest();
    CHECK (sv::toHex (d.data(), d.size()) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST_CASE ("xxh3-128 streaming equals one-shot and separates inputs", "[core][hash]")
{
    std::string data;
    for (int i = 0; i < 100000; ++i) data += (char) (i * 31);
    sv::Xxh3Stream s;
    for (std::size_t off = 0; off < data.size(); off += 777) s.update (data.data() + off, std::min<std::size_t> (777, data.size() - off));
    CHECK (s.digest() == sv::xxh3_128 (data.data(), data.size()));
    CHECK (sv::xxh3_128 ("a", 1).hex() != sv::xxh3_128 ("b", 1).hex());
    CHECK (sv::xxh3_128 ("", 0).hex().size() == 32);
}

TEST_CASE ("JSON parses, writes and canonicalises", "[core][json]")
{
    sv::json::ParseError e;
    auto v = sv::json::parse (R"({"b":1,"a":[true,null,"xé\n"],"c":{"z":2.5,"y":-3}})", &e);
    REQUIRE (v);
    CHECK ((*v)["b"].asNumber() == 1);
    CHECK ((*v)["a"].items().size() == 3);
    CHECK ((*v)["a"].items()[2].asString() == "x\xc3\xa9\n");
    CHECK (sv::json::write (*v, true) == "{\"a\":[true,null,\"x\xc3\xa9\\n\"],\"b\":1,\"c\":{\"y\":-3,\"z\":2.5}}");
    CHECK_FALSE (sv::json::parse ("{\"a\":1,}", &e));
    CHECK_FALSE (sv::json::parse ("[1,2", &e));
    CHECK_FALSE (sv::json::parse ("\"\x01\"", &e));
    auto round = sv::json::parse (sv::json::write (*v));
    REQUIRE (round);
    CHECK (sv::json::write (*round, true) == sv::json::write (*v, true));
}

TEST_CASE ("UUIDs are version 7, unique and time-ordered", "[core]")
{
    std::set<std::string> seen;
    std::string prev;
    for (int i = 0; i < 2000; ++i)
    {
        const auto u = sv::newUuid();
        REQUIRE (u.size() == 36);
        CHECK (u[14] == '7');
        CHECK ((u[19] == '8' || u[19] == '9' || u[19] == 'a' || u[19] == 'b'));
        CHECK (seen.insert (u).second);
        CHECK (u.substr (0, 13) >= prev.substr (0, std::min<std::size_t> (13, prev.size())));
        prev = u;
    }
    CHECK (sv::nowIso().size() == 24);
}

TEST_CASE ("MIDI note names follow the interim D-12 default (C3 = 60)", "[core]")
{
    CHECK (sv::midiNoteName (60) == "C3");
    CHECK (sv::midiNoteName (60, sv::NoteNaming::c4IsMiddleC) == "C4");
    CHECK (sv::midiNoteName (30) == "F#0");
    CHECK (sv::midiNoteName (69, sv::NoteNaming::c4IsMiddleC) == "A4");
}

TEST_CASE ("SPSC queue transfers every item in order without allocating", "[core][rt]")
{
    sv::SpscQueue<int> q (64);
    constexpr int n = 200000;
    std::thread producer ([&] { for (int i = 0; i < n; ++i) while (! q.push (int (i))) std::this_thread::yield(); });
    sv::rt::resetViolations();
    int expected = 0;
    bool inOrder = true;
    while (expected < n)
    {
        sv::rt::RealtimeScope rt;
        int v;
        if (q.pop (v)) { inOrder = inOrder && v == expected; ++expected; }
    }
    CHECK (inOrder);
    producer.join();
    CHECK (sv::rt::violations().allocations == 0);
}

TEST_CASE ("Real-time scope counts allocations", "[core][rt]")
{
    sv::rt::resetViolations();
    { sv::rt::RealtimeScope rt; void* p = ::operator new (64); static void* volatile sink; sink = p; (void) sink; ::operator delete (p); }
    CHECK (sv::rt::violations().allocations == 1);
    CHECK (sv::rt::violations().frees == 1);
    sv::rt::resetViolations();
    if (sv::rt::blockingInstrumented())
    {
        // The interposed lock, wait and I/O hooks really fire (otherwise "zero locks" would prove nothing).
        std::mutex m;
        std::condition_variable cv;
        {
            sv::rt::RealtimeScope rt;
            { std::unique_lock<std::mutex> l (m); cv.wait_for (l, std::chrono::milliseconds (1)); }
            std::this_thread::sleep_for (std::chrono::microseconds (10));
            if (FILE* f = std::fopen ("/dev/null", "r")) std::fclose (f);
        }
        CHECK (sv::rt::violations().locks >= 1);
        CHECK (sv::rt::violations().blocking >= 2);
        CHECK (sv::rt::violations().io >= 1);
        sv::rt::resetViolations();
    }
}

TEST_CASE ("JSON numbers are written in the shortest round-trip form", "[core][json]")
{
    sv::json::Value v = sv::json::Value::array();
    for (double d : { 0.1, 1.0 / 3.0, 170.0, -2.5e-7, 1e300, 46.249999999999993 }) v.push (d);
    const auto text = sv::json::write (v);
    CHECK (text.rfind ("[0.1,0.333333333333333", 0) == 0);
    auto back = sv::json::parse (text);
    REQUIRE (back);
    for (std::size_t i = 0; i < v.items().size(); ++i) CHECK (back->items()[i].asNumber() == v.items()[i].asNumber());
    CHECK (sv::json::write (sv::json::Value (170.0)) == "170");
}
