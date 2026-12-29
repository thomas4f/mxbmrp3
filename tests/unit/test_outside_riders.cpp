// ============================================================================
// tests/unit/test_outside_riders.cpp
// Unit tests for core/outside_riders.h: reading a copy of another plugin's
// outside riders block (sdk/mxbmrp3_outside_riders.h) and the merge that
// gives the handlers one field.
//
// The block is outside input (any program in the game's process can create
// the name), so most cases are the ways it can be wrong: too short, another
// magic, version, game or game version, a header or block size that lies, a
// section whose struct size is not ours or that runs past the block, riders
// wearing the player's number or none, a classification without exactly one
// player row, names the fonts cannot draw, numbers far out of range, ring
// records of the wrong size. Then the merge: the writer's order, the game's
// own row for the player with only the writer's gap, and nothing merged the
// moment the game's field holds another real rider. Track positions: only
// for the writer's own riders, finite, held in range, and after the game's.
// ============================================================================
#include "doctest.h"

#include "core/outside_riders.h"
#include "../integration/harness/outside_block.h"

#include <cmath>
#include <cstring>

using namespace OutsideRiders;

namespace {

constexpr int PLAYER = 23;

// The writer's shape: four riders of its own and the player 3rd
OutsideBlock race() {
    OutsideBlock b;
    b.addEntry(7, "Virt A");
    b.addEntry(12, "Virt B");
    b.addEntry(31, "Virt C");
    b.addEntry(44, "Virt D");
    b.addRow(7, 3, 0);
    b.addRow(12, 3, 1200);
    b.addRow(PLAYER, 3, 2500);
    b.addRow(31, 3, 4100);
    b.addRow(44, 2, 0);
    return b;
}

Reject parse(OutsideBlock& b, Field& f, int player = PLAYER) {
    return parseField(b.bytes.data(), b.bytes.size(), player, f);
}

}  // namespace

TEST_CASE("outside riders: a good block reads as the writer laid it out") {
    OutsideBlock b = race();
    Field f;
    REQUIRE(parse(b, f) == Reject::None);
    CHECK(std::strcmp(f.writerName, "Test Writer") == 0);
    CHECK(f.generation == 1);
    REQUIRE(f.entryCount == 4);
    CHECK(f.entries[0].raceNum == 7);
    CHECK(std::strcmp(f.entries[0].name, "Virt A") == 0);
    CHECK(f.entries[0].outside);
    REQUIRE(f.rowCount == 5);
    const int order[] = {7, 12, PLAYER, 31, 44};
    for (int i = 0; i < 5; ++i) CHECK(f.rows[i].raceNum == order[i]);
    CHECK(f.rows[1].gap == 1200);
}

TEST_CASE("outside riders: a block that is not ours, or lies about itself, is refused") {
    Field f;
    {
        OutsideBlock b = race();
        CHECK(parseField(b.bytes.data(), sizeof(MRP3_OutsideHeader) - 1, PLAYER, f) == Reject::Size);
        CHECK(parseField(nullptr, 0, PLAYER, f) == Reject::Size);
    }
    { OutsideBlock b = race(); b.header().magic = 0x4D585652; CHECK(parse(b, f) == Reject::Magic); }
    { OutsideBlock b = race(); b.header().version = 2; CHECK(parse(b, f) == Reject::Version); }
    { OutsideBlock b = race(); b.header().headerSize = 180; CHECK(parse(b, f) == Reject::Header); }
    {
        // Version 1 grows only at the header's end: a bigger header still reads
        OutsideBlock b(OutsideBlock::RING, sizeof(MRP3_OutsideHeader) + 16);
        b.addEntry(5, "Five");
        b.addRow(5, 1, 0);
        b.addRow(PLAYER, 2, 1000);
        CHECK(parse(b, f) == Reject::None);
        CHECK(f.rowCount == 2);
    }
    {
        // Claims more bytes than we copied: every offset would be unbounded
        OutsideBlock b = race();
        b.header().blockSize = static_cast<uint32_t>(b.bytes.size() + 1);
        CHECK(parse(b, f) == Reject::Header);
    }
    { OutsideBlock b = race(); b.header().game = 2; CHECK(parse(b, f) == Reject::Game); }
    { OutsideBlock b = race(); b.header().interfaceVersion = 8; CHECK(parse(b, f) == Reject::Interface); }
    CHECK(f.rowCount == 0);
    CHECK(f.entryCount == 0);
}

TEST_CASE("outside riders: a section must hold our struct and fit the block") {
    Field f;
    {
        // A reshaped struct would misread every row past the first
        OutsideBlock b = race();
        b.header().sections[MRP3_SECTION_CLASSIFICATION].elemSize = 0x28;
        CHECK(parse(b, f) == Reject::Section);
    }
    {
        OutsideBlock b = race();
        b.header().sections[MRP3_SECTION_ENTRIES].capacity = MAX_ROWS + 1;
        CHECK(parse(b, f) == Reject::Section);
    }
    {
        OutsideBlock b = race();
        b.header().sections[MRP3_SECTION_ENTRIES].count = OutsideBlock::CAP + 1;
        CHECK(parse(b, f) == Reject::Section);
    }
    {
        OutsideBlock b = race();
        b.header().sections[MRP3_SECTION_VEHICLE_DATA].offset = static_cast<uint32_t>(b.bytes.size()) - 8;
        CHECK(parse(b, f) == Reject::Section);
    }
    {
        // Into the header: the counts would read as rows
        OutsideBlock b = race();
        b.header().sections[MRP3_SECTION_ENTRIES].offset = 16;
        CHECK(parse(b, f) == Reject::Section);
    }
    {
        // A section not sent at all is fine
        OutsideBlock b = race();
        MRP3_OutsideSection& s = b.header().sections[MRP3_SECTION_TRACK_POSITIONS];
        s.capacity = 0;
        s.count = 0;
        s.elemSize = 0;
        CHECK(parse(b, f) == Reject::None);
    }
}

TEST_CASE("outside riders: riders wearing the player's number, no number or one twice are dropped") {
    OutsideBlock b;
    b.addEntry(PLAYER, "Wears your number");
    b.addEntry(0, "No number");
    b.addEntry(1000, "Past 999");
    b.addEntry(9, "First nine");
    b.addEntry(9, "Second nine");
    b.addEntry(11, "Left");
    b.array<SPluginsRaceAddEntry_t>(MRP3_SECTION_ENTRIES)[5].m_iUnactive = 1;
    b.addRow(9, 1, 0);
    b.addRow(PLAYER, 1, 900);
    b.addRow(11, 1, 1500);    // not an entry we took
    b.addRow(77, 1, 2000);    // no entry at all
    Field f;
    REQUIRE(parse(b, f) == Reject::None);
    REQUIRE(f.entryCount == 1);
    CHECK(f.entries[0].raceNum == 9);
    CHECK(std::strcmp(f.entries[0].name, "First nine") == 0);
    REQUIRE(f.rowCount == 2);
    CHECK(f.rows[0].raceNum == 9);
    CHECK(f.rows[1].raceNum == PLAYER);
}

TEST_CASE("outside riders: the classification needs exactly one row for the player") {
    Field f;
    {
        // No rows at all: no race on, which is not an error
        OutsideBlock b;
        b.addEntry(9, "Nine");
        CHECK(parse(b, f) == Reject::Empty);
        CHECK(f.entryCount == 0);
    }
    {
        // Only the player in the classification: none of the writer's riders,
        // so no race on (else the player's race would stop counting for nothing)
        OutsideBlock b;
        b.addEntry(9, "Nine");
        b.addRow(PLAYER, 1, 0);
        CHECK(parse(b, f) == Reject::Empty);
        CHECK(f.entryCount == 0);
    }
    {
        OutsideBlock b;
        b.addEntry(9, "Nine");
        b.addRow(9, 1, 0);
        CHECK(parse(b, f) == Reject::Player);
        CHECK(f.rowCount == 0);
    }
    {
        // Twice: the second is a duplicate row, dropped; the first stands
        OutsideBlock b;
        b.addEntry(9, "Nine");
        b.addRow(PLAYER, 1, 0);
        b.addRow(9, 1, 500);
        b.addRow(PLAYER, 1, 900);
        REQUIRE(parse(b, f) == Reject::None);
        CHECK(f.rowCount == 2);
    }
    {
        // The player not identified yet (-1): no row can be theirs
        OutsideBlock b = race();
        CHECK(parse(b, f, -1) == Reject::Player);
    }
}

TEST_CASE("outside riders: names keep their Windows-1252 letters, lose control characters, and numbers stay in range") {
    OutsideBlock b;
    b.addEntry(5, "x");
    SPluginsRaceAddEntry_t& e = b.array<SPluginsRaceAddEntry_t>(MRP3_SECTION_ENTRIES)[0];
    std::memset(e.m_szName, 'A', sizeof(e.m_szName));   // no terminator
    e.m_szName[3] = '\n';
    e.m_szName[4] = static_cast<char>(0xE9);             // "é", Windows-1252 as the game's names
    e.m_szName[5] = static_cast<char>(0x8A);             // "Š": 0x80-0x9f are letters there too
    e.m_szName[6] = 0x7f;
    b.addRow(5, 100000, 2000000000, 0, -50);
    b.addRow(PLAYER, -4, -2000000000);
    Field f;
    REQUIRE(parse(b, f) == Reject::None);
    CHECK(std::strlen(f.entries[0].name) < sizeof(f.entries[0].name));
    CHECK(f.entries[0].name[3] == '?');
    CHECK(f.entries[0].name[4] == static_cast<char>(0xE9));
    CHECK(f.entries[0].name[5] == static_cast<char>(0x8A));
    CHECK(f.entries[0].name[6] == '?');
    CHECK(f.rows[0].numLaps == 9999);
    CHECK(f.rows[0].gap == 86400000);
    CHECK(f.rows[0].bestLap == -1);
    CHECK(f.rows[1].numLaps == 0);
    CHECK(f.rows[1].gap == -86400000);
    b.header().writerName[0] = '\x07';
    REQUIRE(parse(b, f) == Reject::None);
    CHECK(f.writerName[0] == '?');
}

TEST_CASE("outside riders: the merge is the writer's order with the game's own row for the player") {
    OutsideBlock b = race();
    Field f;
    REQUIRE(parse(b, f) == Reject::None);
    Unified::RaceClassificationEntry game[1];
    game[0].raceNum = PLAYER;
    game[0].numLaps = 3;
    game[0].bestLap = 61234;
    game[0].bestLapNum = 2;
    game[0].gap = 0;       // the game's field of one: you, P1
    game[0].penalty = 5000;
    Unified::RaceClassificationEntry out[MAX_ROWS];
    const int n = merge(game, 1, PLAYER, f, out, MAX_ROWS);
    REQUIRE(n == 5);
    CHECK(out[0].raceNum == 7);
    CHECK(out[2].raceNum == PLAYER);
    CHECK(out[2].bestLap == 61234);   // the game's
    CHECK(out[2].penalty == 5000);    // the game's
    CHECK(out[2].gap == 2500);        // the writer's
    CHECK(out[3].raceNum == 31);
    CHECK(merge(game, 1, PLAYER, f, out, 2) == 2);   // never past the room given
}

TEST_CASE("outside riders: nothing is merged once the game's field is more than the player") {
    OutsideBlock b = race();
    Field f;
    REQUIRE(parse(b, f) == Reject::None);
    Unified::RaceClassificationEntry game[2];
    game[0].raceNum = PLAYER;
    game[1].raceNum = 88;   // a real rider joined
    Unified::RaceClassificationEntry out[MAX_ROWS];
    CHECK(merge(game, 2, PLAYER, f, out, MAX_ROWS) == -1);
    game[0].raceNum = 88;
    CHECK(merge(game, 1, PLAYER, f, out, MAX_ROWS) == -1);   // the player not in it
    CHECK(merge(nullptr, 0, PLAYER, f, out, MAX_ROWS) == -1);
    Field empty;
    game[0].raceNum = PLAYER;
    CHECK(merge(game, 1, PLAYER, empty, out, MAX_ROWS) == -1);
}

TEST_CASE("outside riders: ring records read only at the exact size of their struct") {
    OutsideBlock b;
    b.pushLap(7, 2, 61000, 1);
    const MRP3_OutsideRecord& rec = *reinterpret_cast<const MRP3_OutsideRecord*>(
        b.bytes.data() + b.header().ringOffset);
    Unified::RaceLapData lap;
    REQUIRE(toLap(rec, lap));
    CHECK(lap.raceNum == 7);
    CHECK(lap.lapTime == 61000);
    Unified::RaceSplitData split;
    CHECK_FALSE(toSplit(rec, split));    // a lap is not a split
    MRP3_OutsideRecord bad = rec;
    bad.size = 0x1c;
    CHECK_FALSE(toLap(bad, lap));
    bad.size = 0x24;
    CHECK_FALSE(toLap(bad, lap));
}

TEST_CASE("outside riders: track positions only for the writer's riders, finite and in range") {
    OutsideBlock b = race();
    b.addPosition(7, 0.25f, 100.0f, 50.0f);
    b.addPosition(12, 1.5f, 0.0f, 0.0f, 7);    // trackPos past the line, crashed not 0/1
    b.addPosition(99, 0.5f);                   // not one of theirs
    b.addPosition(PLAYER, 0.5f);               // the game owns the player's
    b.addPosition(7, 0.9f);                    // twice
    b.addPosition(31, 0.5f, std::nanf(""), 0.0f);   // not a number
    b.addPosition(44, std::nanf(""));               // nor is its place on the track
    Field f;
    REQUIRE(parse(b, f) == Reject::None);
    Unified::TrackPositionData out[MAX_ROWS];
    const int n = parseMotion(b.bytes.data(), f, out, MAX_ROWS);
    REQUIRE(n == 2);
    CHECK(out[0].raceNum == 7);
    CHECK(out[0].trackPos == doctest::Approx(0.25f));
    CHECK(out[0].posX == doctest::Approx(100.0f));
    CHECK(out[0].posZ == doctest::Approx(50.0f));
    CHECK(out[1].raceNum == 12);
    CHECK(out[1].trackPos == doctest::Approx(1.0f));
    CHECK(out[1].crashed == 1);
}

TEST_CASE("outside riders: the game's track positions come first, and keep their numbers") {
    Unified::TrackPositionData game[1];
    game[0].raceNum = PLAYER;
    game[0].trackPos = 0.4f;
    Unified::TrackPositionData ours[3];
    ours[0].raceNum = 7;
    ours[1].raceNum = PLAYER;   // the game already sent this number: the game's stays
    ours[2].raceNum = 12;
    Unified::TrackPositionData out[MAX_ROWS];
    const int n = mergePositions(game, 1, ours, 3, out, MAX_ROWS);
    REQUIRE(n == 3);
    CHECK(out[0].raceNum == PLAYER);
    CHECK(out[0].trackPos == doctest::Approx(0.4f));
    CHECK(out[1].raceNum == 7);
    CHECK(out[2].raceNum == 12);
    CHECK(mergePositions(game, 1, ours, 3, out, 2) == 2);   // never past the room
}
