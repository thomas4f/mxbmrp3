// ============================================================================
// core/class_underdog.h
// Underdog and Above Your Weight: an MX2 bike against a grid that is mostly MX1.
// Pure, over the class names the game sends with every rider (RaceAddEntry's
// category, "MX1", "MX2 OEM", "MX1-2T OEM"), so the unit suite pins the rule
// without a game (tests/unit/test_achievement_feeds.cpp).
//
// TWO FAMILIES, BY THE NAME'S FIRST WORD. MX1, MX1 OEM and MX1-2T OEM are MX1;
// MX2, MX2 OEM and MX2-2T OEM are MX2. Factory and OEM are deliberately one
// family each: the row is about the bigger class, not the bigger budget.
// Everything else (MX3, MX-E, a mod's own class name) is neither, and counts
// against the majority like any rider not on MX1.
//
// READ AT THE GATE DROP, over the STARTERS (a DNS is not one), because a rider
// who leaves mid-race takes their race entry - and with it their class - away
// before the flag. So the grid is the one that lined up: a rider who joins late
// is not in it, one who leaves is still in it, the same field Survivor reads.
// ============================================================================
#pragma once

namespace ClassUnderdog {

enum class Family { Other, MX1, MX2 };

// "MX1", then the end of the name, a space or a dash. "MX10" is not MX1.
inline Family familyOf(const char* category) {
    if (!category || category[0] != 'M' || category[1] != 'X') return Family::Other;
    const char digit = category[2];
    const char next = digit ? category[3] : '\0';
    if (next != '\0' && next != ' ' && next != '-') return Family::Other;
    if (digit == '1') return Family::MX1;
    if (digit == '2') return Family::MX2;
    return Family::Other;
}

// The floor under the majority: three MX1 bikes, so a one-on-one with a friend
// is not a grid to be the underdog on. Not in the sentence, the way Survivor's
// six-starter floor is not in its.
constexpr int MIN_MX1_RIDERS = 3;

// The player on MX2, and MORE THAN HALF of the other starters on MX1.
inline bool isUnderdog(Family player, int otherStarters, int otherMx1) {
    return player == Family::MX2 && otherMx1 >= MIN_MX1_RIDERS && otherMx1 * 2 > otherStarters;
}

}  // namespace ClassUnderdog
