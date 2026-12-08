/*
 *  Extensions of the game files of each system: the ROM browser shows only
 *  these in the section of a system (Options > Menu > Show All Files: OFF),
 *  and Download Covers looks only for these. Plain C, no console headers
 *  (host test in tests/romext_test.c).
 */
#ifndef _ROMEXT_H_
#define _ROMEXT_H_

/* systems in the order of FILETYPE_MD ... FILETYPE_32X (gx/fileio/file_load.h) */
#define ROMEXT_SYSTEMS 6

/* the extensions of a system, " md gen ... " (NULL for another type) */
const char *romext_list(int type);

/* 1 if a file of this name is a game file of the system (by its extension,
   any case); shared extensions (bin, zip) are games of several systems */
int romext_match(int type, const char *name);

#endif
