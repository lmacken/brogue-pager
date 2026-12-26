// pager_save.c - a game is there again at once
//
// Brogue saves no games: it records what was pressed, and plays all of that
// again to get back. On a PC that takes a second or two; on the Pager it would
// be minutes for a long game. So there is a picture of the engine's memory
// beside the recording, now and then a new one, and only what was pressed
// since is played again.
//
//   The Makefile puts all of the engine's variables into two sections, and
//   what the engine allocates comes from the arena in here. Those three are a
//   snapshot. As it is full of pointers it is good for the very same program
//   only: anything about it that is not as expected, and the whole recording
//   is played, as Brogue would have. The recording is the saved game; a
//   snapshot can be thrown away at any time.
//
//   It is made when nobody presses anything, between two turns, and written by
//   a thread.
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "platform.h"
#include "pager.h"
#include "pager_hooks.h"
#include "pager_view.h"

#define SHOT_SUFFIX ".brogueshot"
#define HEADER      36          // of a recording: it changes all the time

int save_slow;                  // no snapshots are used

// ---- the engine's memory ------------------------------------------------------------------------
#ifdef SNAPSHOTS

#define ARENA (24u << 20)       // (what is not touched takes no memory)
#define KINDS 96
#define HEAD  16                // before each piece: which size it is

static uint8_t arena[ARENA] __attribute__((aligned(16)));
static struct { uint32_t used, outside; void *free[KINDS]; } heap;

// Sizes go up by a quarter or less, and a piece keeps its size for good: the
// engine asks for the same few again and again.
static uint32_t size_of(int kind)
{
	return kind < 4 ? (kind + 1) * 16 : (uint32_t)(4 + kind % 4 + 1) * 16 << (kind / 4 - 1);
}

static int kind_of(size_t n)
{
	int k = 0;

	if (n > 64) for (k = 4; size_of(k + 3) < n; k += 4) { }
	while (size_of(k) < n) k++;
	return k;
}

void *engine_malloc(size_t n)
{
	int k;
	uint32_t whole;
	uint8_t *p;

	if (n > ARENA / 2) goto outside;
	k = kind_of(n);
	if (heap.free[k]) {
		p = heap.free[k];
		heap.free[k] = *(void **)p;
		return p;
	}
	whole = size_of(k) + HEAD;
	if (heap.used + whole > ARENA) goto outside;
	p = arena + heap.used;
	heap.used += whole;
	*(uint32_t *)p = k;
	return p + HEAD;
outside:
	heap.outside = 1;               // (no more snapshots of this game)
	return malloc(n);
}

void engine_free(void *p)
{
	int k;

	if ((uint8_t *)p < arena || (uint8_t *)p >= arena + ARENA) {
		free(p);
		return;
	}
	k = *(uint32_t *)((uint8_t *)p - HEAD);
	*(void **)p = heap.free[k];
	heap.free[k] = p;
}

void *engine_calloc(size_t n, size_t each)
{
	void *p = engine_malloc(n * each);

	if (p) memset(p, 0, n * each);
	return p;
}

void *engine_realloc(void *old, size_t n)
{
	void *p;
	uint32_t had;

	if (!old) return engine_malloc(n);
	if ((uint8_t *)old < arena || (uint8_t *)old >= arena + ARENA) return realloc(old, n);
	had = size_of(*(uint32_t *)((uint8_t *)old - HEAD));
	if (had >= n) return old;
	p = engine_malloc(n);
	if (!p) return NULL;
	memcpy(p, old, had);
	engine_free(old);
	return p;
}

void pagerFree(void *p) { engine_free(p); }

// the engine's variables: see pager.ld
extern uint8_t __start_engine_data[], __stop_engine_data[], __start_engine_bss[], __stop_engine_bss[];

static struct part { uint8_t *at; uint32_t n; } parts[4];

static uint32_t memory(void)
{
	int i;
	uint32_t n = 0;

	parts[0] = (struct part){ (uint8_t *)&heap, sizeof(heap) };
	parts[1] = (struct part){ __start_engine_data, __stop_engine_data - __start_engine_data };
	parts[2] = (struct part){ __start_engine_bss, __stop_engine_bss - __start_engine_bss };
	parts[3] = (struct part){ arena, heap.used };
	for (i = 0; i < 4; i++) n += parts[i].n = (parts[i].n + 3) & ~3u;
	return n;
}

// What was given back still has in it what it was: that is nothing to keep
static void wipe(void)
{
	unsigned k;
	uint8_t *p;

	for (k = 0; k < sizeof(heap.free) / sizeof(*heap.free); k++)
		for (p = heap.free[k]; p; p = *(void **)p) memset(p + sizeof(void *), 0, size_of(k) - sizeof(void *));
}

// ---- packed: most of it is the same word over and over ------------------------------------------------

struct shot {
	char magic[4];
	uint32_t program;               // the very program that made it
	uint32_t sizes[4], words, packed;       // of what is in it; in words when packed
	uint32_t recorded, record;      // how much of the recording it stands for, and its checksum
};
#define MAGIC "BSH1"

static uint32_t crc(uint32_t c, const void *data, size_t n)
{
	static uint32_t table[256];
	const uint8_t *p = data;
	int i, j;

	if (!table[1])
		for (i = 0; i < 256; i++) {
			uint32_t v = i;

			for (j = 0; j < 8; j++) v = v >> 1 ^ (v & 1 ? 0xedb88320u : 0);
			table[i] = v;
		}
	c = ~c;
	while (n--) c = c >> 8 ^ table[(c ^ *p++) & 255];
	return ~c;
}

// (one word: how many, times two, and whether they are all the same)
static uint32_t pack(uint32_t *to)
{
	uint32_t *out = to;
	int i;

	for (i = 0; i < 4; i++) {
		const uint32_t *p = (const uint32_t *)parts[i].at, *end = p + parts[i].n / 4;

		while (p < end) {
			const uint32_t *q = p, *from;

			while (q < end && *q == *p) q++;
			if (q - p >= 3) {
				*out++ = (q - p) << 1 | 1;
				*out++ = *p;
				p = q;
				continue;
			}
			from = p;
			while (p < end && !(p + 2 < end && p[0] == p[1] && p[1] == p[2])) p++;
			*out++ = (p - from) << 1;
			memcpy(out, from, (p - from) * 4);
			out += p - from;
		}
	}
	return out - to;
}

// Into those places, or only to see if it fits
static int unpack(const uint32_t *in, uint32_t words, const uint32_t sizes[4], int really)
{
	const uint32_t *end = in + words;
	int i;

	for (i = 0; i < 4; i++) {
		uint32_t *to = (uint32_t *)parts[i].at, left = sizes[i] / 4;

		while (left) {
			uint32_t n, same;

			if (in >= end) return 0;
			same = *in & 1, n = *in++ >> 1;
			if (!n || n > left || (size_t)(end - in) < (same ? 1 : n)) return 0;
			if (really && same) { uint32_t v = *in, k; for (k = 0; k < n; k++) to[k] = v; }
			else if (really) memcpy(to, in, n * 4);
			in += same ? 1 : n;
			to += n, left -= n;
		}
	}
	return in == end;
}

static void *whole_file(const char *path, long *n)
{
	FILE *f = fopen(path, "rb");
	uint8_t *p = NULL;

	*n = 0;
	if (!f) return NULL;
	if (!fseek(f, 0, SEEK_END) && (*n = ftell(f)) > 0) {
		rewind(f);
		p = malloc(*n);
		if (p && fread(p, 1, *n, f) != (size_t)*n) free(p), p = NULL;
	}
	fclose(f);
	return p;
}

static uint32_t this_program(void)
{
	static uint32_t c;
	long n;
	void *p;

	if (c) return c;
	p = whole_file("/proc/self/exe", &n);
	c = p ? crc(0, p, n) | 1 : 0;
	free(p);
	return c;
}

static uint32_t recording(const char *path, uint32_t length)
{
	long n;
	uint8_t *p = whole_file(path, &n);
	uint32_t c = p && n >= (long)length && length > HEADER ? crc(0, p + HEADER, length - HEADER) | 1 : 0;

	free(p);
	return c;
}
#else
void pagerFree(void *p) { free(p); }
#endif

// ---- writing it ------------------------------------------------------------------------------------------

static void beside(const char *path, char to[BROGUE_FILENAME_MAX + 20])
{
	int n = strlen(path) - strlen(GAME_SUFFIX);

	if (n < 0 || strcmp(path + n, GAME_SUFFIX)) n = strlen(path);
	snprintf(to, BROGUE_FILENAME_MAX + 20, "%.*s" SHOT_SUFFIX, n, path);
}

static struct job { char game[BROGUE_FILENAME_MAX]; void *data; size_t n; } job;
static pthread_t writer;
static int writing;

static int sync_file(const char *path)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC), bad;

	if (fd < 0) return -1;
	bad = fsync(fd);
	close(fd);
	return bad;
}

static void *write_it(void *unused)
{
	char to[BROGUE_FILENAME_MAX + 20], tmp[BROGUE_FILENAME_MAX + 24];
	const char *p = job.data;
	size_t left = job.n;
	int fd, bad;

	(void)unused;
	sync_file(job.game);            // the recording first: it is the game
	if (!p) return NULL;
	beside(job.game, to);
	snprintf(tmp, sizeof(tmp), "%s.new", to);
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	bad = fd < 0;
	while (!bad && left) {
		ssize_t n = write(fd, p, left);

		if (n <= 0) bad = 1;
		else p += n, left -= n;
	}
	if (fd >= 0) bad |= fsync(fd) | close(fd);
	if (bad || rename(tmp, to)) unlink(tmp);
	sync_file(".");
	free(job.data);
	job.data = NULL;
	return NULL;
}

void save_wait(void)
{
	if (writing) pthread_join(writer, NULL);
	writing = 0;
}

static void write_soon(void *data, size_t n)
{
	save_wait();
	snprintf(job.game, sizeof(job.game), "%s", currentFilePath);
	job.data = data, job.n = n;
	if (pthread_create(&writer, NULL, write_it, NULL)) write_it(NULL);
	else writing = 1;
}

// ---- no room ---------------------------------------------------------------------------------------------

static int cannot;                      // it could not be written the last time

static int written(const unsigned char *data, unsigned long n)
{
	int fd = open(currentFilePath, O_WRONLY | O_APPEND | O_CLOEXEC);
	unsigned long done = 0;
	struct stat st;
	ssize_t w;

	if (fd < 0) return 0;
	if (fstat(fd, &st)) n = 1, done = 0;
	else while (done < n && ((w = write(fd, data + done, n - done)) > 0 || (w < 0 && errno == EINTR))) done += w > 0 ? w : 0;
	if (done < n && ftruncate(fd, st.st_size)) perror(currentFilePath);
	return close(fd) == 0 && done == n;
}

// All of it, or nothing, and later once more: after a hole in the recording
// nothing of it can be played. A dialog only when no more can be kept in memory.
boolean pager_append(const unsigned char *data, unsigned long n)
{
	while (!written(data, n)) {
		if (!cannot && !play_auto) messageWithColor("This game cannot be saved! Is there no room left?", &badMessageColor, 0);
		cannot = 1;
		if (n < INPUT_RECORD_BUFFER_THRESHOLD) return false;
		ui_ask("There is no room for this game any more. Make some on the Pager, and it goes on.", "Try again", NULL);
	}
	cannot = 0;
	return true;
}

static long room(void)                  // in KB
{
	struct statvfs v;

	return statvfs(".", &v) ? 0 : (long)((unsigned long long)v.f_bavail * v.f_frsize >> 10);
}

int save_possible(void)                 // may a game begin?
{
	char s[120];

	if (access(".", W_OK)) {
		ui_say("Nothing can be written into the folder for the saved games.");
		return 0;
	}
	if (room() > 4096) return 1;
	snprintf(s, sizeof(s), "There is hardly any room left on the Pager: %ld KB. It may be that this game cannot be saved.", room());
	return ui_ask(s, "Play", "Back");
}

// ---- the last one ------------------------------------------------------------------------------------------

// The Pager's clock is wrong until it has been on the internet, so the dates of
// the files do not tell which one it was.
#define LAST "last-played"

static void remember(void)
{
	static char told[BROGUE_FILENAME_MAX];
	FILE *f;

	if (!strcmp(told, currentFilePath) || !(f = fopen(LAST, "w"))) return;
	snprintf(told, sizeof(told), "%s", currentFilePath);
	fprintf(f, "%s\n", told);
	fclose(f);
}

void save_last(char name[], int most)
{
	FILE *f = fopen(LAST, "r");

	if (!f || !fgets(name, most, f)) name[0] = 0;
	name[strcspn(name, "\n")] = 0;
	if (f) fclose(f);
}

// ---- when ---------------------------------------------------------------------------------------------------

static int soon;
static unsigned long shot_turn, saved_turn;

void save_soon(void) { soon = 1; }

static int may_save(void)
{
	return rogue.recording && rogue.gameInProgress && !rogue.gameHasEnded && !rogue.playbackMode && currentFilePath[0]
		&& !(player.bookkeepingFlags & MB_IS_DYING);
}

unsigned long pager_whole;

void save_now(int whole)
{
	void *data = NULL;
	size_t n = 0;
	long recorded;

	if (!may_save()) return;
	if (whole) pagerWhole();
	recorded = pagerRecorded();
	remember();
	saved_turn = rogue.absoluteTurnNumber;
	if (whole) shot_turn = saved_turn, soon = 0;    // (if there can be none, then not at every moment again)
#ifdef SNAPSHOTS
	save_wait();
	if (whole && !cannot && !heap.outside && this_program()) {
		struct shot *s;
		uint32_t bytes;

		wipe();
		bytes = memory();

		data = malloc(sizeof(*s) + bytes + bytes / 2 + 64);
		if (data) {
			s = data;
			memcpy(s->magic, MAGIC, 4);
			s->program = this_program();
			for (n = 0; n < 4; n++) s->sizes[n] = parts[n].n;
			s->recorded = recorded;
			s->record = recording(currentFilePath, recorded);
			s->words = pack((uint32_t *)(s + 1));
			s->packed = crc(0, s + 1, s->words * 4);
			n = sizeof(*s) + s->words * 4;
			if (!s->record || room() < (long)(n >> 9) + 1024) free(data), data = NULL, n = 0;
		}
	}
#else
	(void)whole, (void)recorded;
#endif
	write_soon(data, n);
}

// Nobody has pressed anything for so long
void save_run(int idle)
{
	unsigned long turn = rogue.absoluteTurnNumber;

	if (idle < 400 || play_auto) return;
	if ((soon && turn != shot_turn) || (idle > 3000 && turn > shot_turn + 150)) save_now(1);
	else if (idle > 1500 && turn != saved_turn) save_now(0);
}

void save_forget(const char *path)
{
	char shot[BROGUE_FILENAME_MAX + 20];

	beside(path, shot);
	unlink(shot);
}

void pager_cut(const char *path, long length)
{
	struct stat st;

	if (!stat(path, &st) && st.st_size > length && truncate(path, length)) perror(path);
}

void pager_leave(void)
{
	if (rogue.playbackMode) return;
	soon = 1;
	save_now(1);
	save_wait();
	if (cannot && !ui_ask("This game cannot be saved: there is no room. What you did last will be lost.", "Leave", "Stay")) return;
	rogue.gameHasEnded = true;
	rogue.gameExitStatusCode = EXIT_STATUS_SUCCESS;
	rogue.recording = false;
}

void pager_ended(void)
{
	save_wait();
	save_forget(currentFilePath);
}

// ---- a game that is damaged ------------------------------------------------------------------------------------

static struct { int on, failed; long good, limit, all; } load;

void pager_load_begins(void) { load.on = 1, load.failed = 0, load.good = 0; }

// (Where the header says something else, the power was gone before it was written)
long pager_load_limit(long length)
{
	struct stat st;

	if (!stat(currentFilePath, &st) && st.st_size > HEADER) length = st.st_size;
	load.all = length;
	return load.limit && load.limit < length ? load.limit : length;
}

boolean pager_load_is_over(void) { return load.on && load.failed; }

void save_loading(long at)
{
	if (at < 0 && !load.failed) load.on = 0, load.limit = 0;
	else if (at >= 0 && !load.failed) load.good = at;
}

boolean pager_load_failed(void)
{
	if (!load.on) return false;
	load.failed = 1;
	rogue.gameHasEnded = rogue.playbackOOS = rogue.disturbed = true;        // (which leads out of everything)
	return true;
}

// The last that is in this game is its end. (The Pager was switched off when
// the hero had just died.)
static void bury(void)
{
	char path[BROGUE_FILENAME_MAX];

	rogue.playbackMode = false;
	recordingBufferIdx = 0;
	pager_ended();
	saveRecordingNoPrompt(path);
	rogue.playbackMode = true;
	if (!play_auto) ui_say("This game had come to its end. It is among the recordings now.");
}

boolean pager_load_again(void)
{
	char s[120];
	int good = load.good > 38 && load.good != load.limit;

	if (!load.failed) {
		load.limit = 0;
		view_forget_messages(); // (what was said on the way)
		if (rogue.gameHasEnded && !rogue.gameInProgress) bury();
		return false;
	}
	load.on = load.failed = 0;
	if (good && load.all - load.good < 40) {        // the last command is not all there: then without that
		load.limit = load.good;
		return true;
	}
	snprintf(s, sizeof(s), "This game is damaged. It is good up to turn %lu. Go on from there?", rogue.absoluteTurnNumber);
	if (good && (play_auto || ui_ask(s, "Go on", "Leave it"))) {
		load.limit = load.good;
		return true;
	}
	load.limit = 0;
	if (!good && !play_auto && ui_ask("This game is damaged, and cannot be read. Delete it?", "Delete", "Keep")) {
		save_forget(currentFilePath);
		remove(currentFilePath);
	}
	return false;
}

// ---- and back --------------------------------------------------------------------------------------------------

boolean pager_resume(const char *given)
{
	char path[BROGUE_FILENAME_MAX], from[BROGUE_FILENAME_MAX + 20];

	snprintf(path, sizeof(path), "%s", given);      // (that one is in the memory that is about to change)
	save_wait();
	shot_turn = saved_turn = soon = 0;
	beside(path, from);
#ifdef SNAPSHOTS
	if (!save_slow) {
		long n;
		struct shot *s = whole_file(from, &n);
		int good = 0;

		memory();
		if (s && n > (long)sizeof(*s) && !memcmp(s->magic, MAGIC, 4) && s->program == this_program()
		    && s->sizes[0] == parts[0].n && s->sizes[1] == parts[1].n && s->sizes[2] == parts[2].n
		    && s->sizes[3] <= ARENA && !(s->sizes[3] & 3) && n - sizeof(*s) == s->words * 4ull
		    && s->packed == crc(0, s + 1, s->words * 4) && s->record && s->record == recording(path, s->recorded))
			good = unpack((uint32_t *)(s + 1), s->words, s->sizes, 0);
		if (good) {
			long recorded = s->recorded;

			unpack((uint32_t *)(s + 1), s->words, s->sizes, 1);
			strcpy(currentFilePath, path);
			strcpy(rogue.currentGamePath, path);
			rogue.playbackMode = rogue.playbackFastForward = true;
			rogue.playbackPaused = rogue.playbackOOS = rogue.playbackBetweenTurns = false;
			rogue.recording = false;
			rogue.RNG = RNG_SUBSTANTIVE;
			rogue.nextAnnotationTurn = -1;
			pagerContinue(recorded);
			settings_apply();
			refreshScreen();
			shot_turn = saved_turn = rogue.absoluteTurnNumber;
		}
		free(s);
		if (getenv("BROGUE_SAYS")) fprintf(stderr, "brogue: %s: %s\n", from, good ? "a snapshot" : "no snapshot");
		return good;
	}
#endif
	return false;
}
