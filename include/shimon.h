#ifndef SHIMON_H
#define SHIMON_H

// =============================================================================
// SHIMON BUTTERFLY SIMON SAYS GAME - CONFIGURATION HEADER
// =============================================================================
// This file contains all user-configurable settings for the Shimon game.
// Pins and hardware constants shared with the party-only build live in board.h.
// Modify these values to customize the game experience without touching the main code.
// =============================================================================

#define SHIMON_VERSION "1.0"

#include "board.h"  // Shared pins, hardware limits, debounce and system constants

// --- Game Timing Configuration ---
// Adjust these values to change game difficulty and pacing

// Sequence Display Timing
constexpr unsigned long CUE_ON_MS_DEFAULT = 450;    // How long each LED stays on (ms)
constexpr unsigned long CUE_ON_MS_MIN = 250;        // Minimum LED on-time at high levels
constexpr unsigned long CUE_GAP_MS_DEFAULT = 250;   // Gap between LED cues (ms)
constexpr unsigned long CUE_GAP_MS_MIN = 120;       // Minimum gap at high levels

// Player Input Settings
constexpr unsigned long INPUT_TIMEOUT_MS_DEFAULT = 3000;  // Time limit for player input
constexpr unsigned long INPUT_TIMEOUT_MS_MIN = 1800;      // Minimum timeout at high levels

// Difficulty Progression - separate controls for sequence display vs player input
constexpr float SEQUENCE_SPEED_STEP = 0.97f;     // Sequence display acceleration (every 3 levels)
constexpr float INPUT_SPEED_STEP = 0.97f;        // Input timeout acceleration (every 3 levels)
constexpr uint8_t MAX_SEQUENCE_LENGTH = 64;      // Maximum sequence length
constexpr uint8_t MAX_SAME_COLOR = 2;            // Max consecutive identical colors in sequence

// --- Invite System Configuration ---
// Control how often the game invites players when idle
constexpr unsigned long INVITE_INTERVAL_MIN_SEC = 20;   // Minimum time between invites (seconds)
constexpr unsigned long INVITE_INTERVAL_MAX_SEC = 45;   // Maximum time between invites (seconds)
constexpr unsigned long POST_GAME_COOLDOWN_MS = 2500;   // Silent pause after game over before the post-game invite (ms)
// First invite plays immediately on entering IDLE after boot (game_init sets nextInviteDelay = 0)

// --- Audio Configuration ---
// Note: Only applies to real hardware with DFPlayer Mini
constexpr uint8_t DFPLAYER_VOLUME = 25;          // Volume level (0-30)
constexpr uint8_t DFPLAYER_EQ = 0;               // EQ setting (0=Normal, 1=Pop, 2=Rock, etc.)

// Audio File Mapping (do not change unless you modify the SD card structure)
constexpr uint8_t AUDIO_INVITE_COUNT = 5;        // Number of invite audio files (0001-0005.mp3)
constexpr uint8_t AUDIO_INSTRUCTIONS = 11;       // Instructions file (0011.mp3)

// Color-specific Instructions Files (for future logic implementation)
constexpr uint8_t AUDIO_INSTRUCTIONS_BLUE = 12;     // Blue-themed instructions (0012.mp3)
constexpr uint8_t AUDIO_INSTRUCTIONS_RED = 13;      // Red-themed instructions (0013.mp3)
constexpr uint8_t AUDIO_INSTRUCTIONS_GREEN = 14;    // Green-themed instructions (0014.mp3)
constexpr uint8_t AUDIO_INSTRUCTIONS_YELLOW = 15;   // Yellow-themed instructions (0015.mp3)
constexpr uint8_t AUDIO_WRONG = 51;              // Wrong button press (0051.mp3)
constexpr uint8_t AUDIO_TIMEOUT = 52;            // Timeout notification (0052.mp3)

// Game Over Messages (personalized based on difficulty and score)
constexpr uint8_t AUDIO_GAME_OVER_NOVICE_STRONG = 53;       // 0053.mp3 - Novice, score >= 8
constexpr uint8_t AUDIO_GAME_OVER_INTERMEDIATE_STRONG = 54; // 0054.mp3 - Intermediate, score >= 8
constexpr uint8_t AUDIO_GAME_OVER_ADVANCED_STRONG = 55;     // 0055.mp3 - Advanced, score >= 10
constexpr uint8_t AUDIO_GAME_OVER_PRO_STRONG = 56;          // 0056.mp3 - Pro, score >= 10
constexpr uint8_t AUDIO_GAME_OVER_MEDIOCRE = 57;            // 0057.mp3 - Below threshold for any level
constexpr uint8_t AUDIO_NEW_HIGH_SCORE = 71;                // 0071.mp3 - New high score (plays after 0051/0052)
constexpr uint8_t AUDIO_GAME_OVER_GENERAL = 58;             // 0058.mp3 - General game over (plays after personalized)

// Color Audio Files for sequence display (migrated to /mp3/ directory)
constexpr uint8_t AUDIO_COLOR_BLUE = 61;         // /mp3/0061.mp3 - "Blue"
constexpr uint8_t AUDIO_COLOR_RED = 62;          // /mp3/0062.mp3 - "Red"
constexpr uint8_t AUDIO_COLOR_GREEN = 63;        // /mp3/0063.mp3 - "Green"
constexpr uint8_t AUDIO_COLOR_YELLOW = 64;       // /mp3/0064.mp3 - "Yellow"

// --- Multiple Audio Variations Configuration ---
// New audio variation system for frequently repeated messages
constexpr uint8_t MYTURN_BASE = 21;              // "My Turn" base file number (0021-0025.mp3)
constexpr uint8_t MYTURN_COUNT = 5;              // Number of "My Turn" variations

constexpr uint8_t YOURTURN_BASE = 31;            // "Your Turn" base file number (0031-0035.mp3)
constexpr uint8_t YOURTURN_COUNT = 5;            // Number of "Your Turn" variations

constexpr uint8_t POSITIVE_BASE = 41;            // Positive feedback base file number (0041-0045.mp3)
constexpr uint8_t POSITIVE_COUNT = 5;            // Number of positive feedback variations

// Anti-repetition tracking
constexpr bool ENABLE_ANTI_REPETITION = true;    // Avoid playing same variation twice in a row

// --- Game Features Configuration ---
// Toggle these features on/off as desired

// Confuser Mode Settings
constexpr bool CONFUSER_MUST_DIFFER = true;      // If true, spoken color must differ from LED color
// Note: ENABLE_AUDIO_CONFUSER is configured automatically based on selected difficulty level

// --- Scoring ---
// Score = length of the longest sequence the player repeated correctly (0 if the first one failed).
// Strong-scorer thresholds pick the personalized game over message (0053-0056 vs 0057)
// and the celebration pattern.
constexpr uint8_t STRONG_SCORE_BLUE_RED     = 8;   // Novice / Intermediate
constexpr uint8_t STRONG_SCORE_GREEN_YELLOW = 10;  // Advanced / Pro

// --- High Scores & Game Counter (persisted in NVS, survive power-down) ---
// Initial high score per difficulty (Blue, Red, Green, Yellow), used until a player beats it.
// Only applies while NVS holds no value for that difficulty — changing it later does not
// overwrite a high score already stored on the device.
constexpr uint8_t HISCORE_INIT[4] = {7, 7, 7, 7};
constexpr unsigned long HISCORE_ROTATE_MS = 80;  // Wing step time for the new-high-score rotation

// --- Stats Mode (Wi-Fi access point, http://192.168.4.1) ---
#define STATS_WIFI_SSID "Shimon-Stats"
#define STATS_WIFI_PASS "shimon2026"   // WPA2, min 8 characters

// Debug Settings
constexpr unsigned long DEBUG_INTERVAL_MS = 5000; // Debug message interval in idle

// Visual Effect Durations (for blocking sequences like boot, invite, instructions)
constexpr unsigned long BOOT_WAVE_DELAY_MS = 150;           // Boot rainbow wave speed
constexpr unsigned long INSTRUCTIONS_PATTERN_DELAY_MS = 300; // Instructions pattern timing

// =============================================================================
// END OF USER CONFIGURATION
// =============================================================================
// Do not modify anything below this line unless you understand the code structure
// =============================================================================

// --- Game Health ---
constexpr uint8_t  AUDIO_FAIL_THRESHOLD      = 3;       // consecutive audio timeouts → passive

#endif // SHIMON_H