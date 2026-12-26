// radio.c - what the radio hears comes from strangers: names of networks out of
// good, damaged and made up beacons. Built and run by tests/run, with the
// memory checks.
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pager.h"

static int beacon(uint8_t *f, const char *name, int len)
{
	int n = 8 + 24 + 12;

	memset(f, 0, n);
	f[2] = 8;               // a radiotap header, of 8 bytes
	f[8] = 0x80;            // a beacon
	f[n++] = 0;             // the name
	f[n++] = len;
	memcpy(f + n, name, len);
	n += len;
	memcpy(f + n, "\x01\x04\x82\x84\x8b\x96", 6);    // and speeds
	return n + 6;
}

static void expect(int ok, const char *what)
{
	if (ok) return;
	fprintf(stderr, "%s\n", what);
	exit(1);
}

int main(void)
{
	uint8_t f[600], *exact;
	char name[33], zeros[32] = "", most[33];
	int n, i, k, got = 0;

	n = beacon(f, "CoffeeShop", 10);
	expect(radio_name(f, n, name) && !strcmp(name, "CoffeeShop"), "a good name does not come out");
	f[2] = 18, memmove(f + 18, f + 8, n - 8), memset(f + 8, 0, 10);
	expect(radio_name(f, n + 10, name) && !strcmp(name, "CoffeeShop"), "a longer radiotap header");
	n = beacon(f, "\x1b[31m\n\xff", 7);
	expect(radio_name(f, n, name) && !strcmp(name, "?[31m??"), "signs that are none are shown");
	memset(most, 'x', 32), most[32] = 0;
	n = beacon(f, most, 32);
	expect(radio_name(f, n, name) && !strcmp(name, most), "32 letters");
	n = beacon(f, zeros, 0);
	expect(!radio_name(f, n, name), "a hidden name of no letters");
	n = beacon(f, zeros, 9);
	expect(!radio_name(f, n, name), "a hidden name of zeros");
	n = beacon(f, "CoffeeShop", 10);
	f[8] = 0x40;
	expect(!radio_name(f, n, name), "no beacon");

	// Each in a piece of memory of just its size, so that a byte too far is seen
	srand(1);
	for (i = 0; i < 400000; i++) {
		if (i % 4) {
			n = beacon(f, "CoffeeShop", 10);
			for (k = rand() % 4; k >= 0; k--) f[rand() % n] = rand();
			if (rand() % 2) n = rand() % (n + 1);
		} else {
			n = rand() % 80;
			for (k = 0; k < n; k++) f[k] = rand();
			if (n > 9) f[0] = 0, f[2] = 8, f[3] = 0, f[8] = 0x80;
		}
		exact = malloc(n ? n : 1);
		memcpy(exact, f, n);
		memset(name, 'x', sizeof(name));
		if (radio_name(exact, n, name)) {
			got++;
			expect(memchr(name, 0, sizeof(name)) != NULL, "a name without an end");
			for (k = 0; name[k]; k++) expect(name[k] >= 32 && name[k] < 127, "a sign that is none");
		}
		free(exact);
	}
	expect(got > 1000, "hardly a name was found");
	return 0;
}
