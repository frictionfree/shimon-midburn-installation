#ifndef SHIMON_H
#define SHIMON_H

// =============================================================================
// SHIMON PARTY - CONFIGURATION HEADER (party-only build)
// =============================================================================
// Build-specific settings for the party-only firmware (Variant P board).
// Pins and hardware constants shared with the game-only build live in board.h.
// Party Mode tuning still lives in mode_party.cpp (moves here in P6 —
// PARTY_ONLY_REQUIREMENTS.md §8).
// =============================================================================

#define SHIMON_VERSION "1.0"

#include "board.h"  // Shared pins, hardware limits, debounce and system constants

#endif // SHIMON_H
