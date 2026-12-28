#pragma once
#include <stdint.h>
#include <stdbool.h>

// The numbers of the AI usage page, as the computer sends them.
#define USAGE_STALE 900 // Seconds without news from the computer.
#define USAGE_CARDS 3
enum { USAGE_5H, USAGE_WEEK, USAGE_KINDS };
typedef struct {
    bool on, timed; // timed: the reset is known.
    uint8_t used;   // Percent.
    uint32_t left;  // Seconds until the reset, counted from the moment of arrival.
} usage_window_t;
typedef struct {
    char name[13];
    bool ok;
    usage_window_t window[USAGE_KINDS];
} usage_card_t;
typedef struct {
    char at[6]; // Local time of the numbers.
    uint8_t cards;
    usage_card_t card[USAGE_CARDS];
} usage_t;
