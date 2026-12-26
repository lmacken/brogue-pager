// pager_radio.c - which network a frame out of the air is from
//
// For "a dungeon from the air": Wi-Fi networks say their names ten times a
// second, in frames called beacons. A radio that listens (the Pager has two)
// hears them without sending anything. This takes such a frame apart; it is
// from strangers, so nothing in it is believed.
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.

#include <string.h>

#include "pager.h"

int radio_name(const uint8_t *f, int n, char name[33])
{
	int at, i, len;

	// a radiotap header, which says how long it is, and then 802.11
	if (n < 4 || f[0] != 0) return 0;
	at = f[2] | f[3] << 8;
	if (at < 8 || at + 24 + 12 + 2 > n) return 0;
	if (f[at] != 0x80) return 0;            // a beacon
	at += 24 + 12;                          // its header, and the time, interval and abilities
	while (at + 2 <= n) {
		len = f[at + 1];
		if (at + 2 + len > n) return 0;
		if (f[at] == 0) {               // the name
			int any = 0;

			if (len < 1 || len > 32) return 0;
			for (i = 0; i < len; i++) {
				uint8_t c = f[at + 2 + i];

				name[i] = c >= 32 && c < 127 ? c : '?';
				any |= c;
			}
			name[len] = 0;
			return any != 0;        // (all zeros: it does not want to say)
		}
		at += 2 + len;
	}
	return 0;
}
