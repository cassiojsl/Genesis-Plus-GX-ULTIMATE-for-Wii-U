/*
 *  Cover download (Wii U): which libretro-thumbnails box art is the one of a
 *  game file. Plain C, no console headers (host test in tests/covermatch_test.c).
 *
 *  The box arts are named after the No-Intro names of the games
 *  ("Sonic The Hedgehog (USA, Europe).png"). A game file with that name is
 *  found as it is; for the other names (GoodTools tags, a name of its own) the
 *  title without its tags is compared, then the title written in the header
 *  of the game, and the region of the file chooses between the box arts.
 */
#ifndef _COVERMATCH_H_
#define _COVERMATCH_H_

#include <stddef.h>

/* the file name of a thumbnail for a game name: & * / : ` < > ? \ | " are _ */
void cm_thumb_name(const char *name, char *out, size_t size);

/* title key of a name: no extension, no (...) [...] tags, ", The" put in
   front, lowercase letters and digits only ("Sonic The Hedgehog (W) [!].md"
   and "SONIC THE               HEDGEHOG" are both "sonicthehedgehog") */
void cm_title_key(const char *name, int has_ext, char *out, size_t size);

/* the title in the header of a Sega game, from the first bytes of its file:
   a cartridge ("SEGA" at 0x100), a CD image of 2048 or 2352 byte sectors
   ("SEGADISCSYSTEM" at 0 or 0x10); the overseas title, else the domestic
   one. Returns 1 if found. */
int cm_header_title(const unsigned char *buf, size_t len, char *out, size_t size);

/* the box art of a game: names[] are the thumbnail names (without .png),
   keys[] their title keys (cm_title_key), header_title the title from the
   game's header or NULL. Returns the index in names[], or -1. */
int cm_match(const char *rom_name, const char *header_title,
             const char *const *names, const char *const *keys, int n);

#endif
