/*
 *  Which covers exist (Wii U ROM browser): the names of the files of a
 *  covers folder, read once, so that the browser does not ask the SD card or
 *  the USB drive for every game it passes (on a FAT drive a name that is not
 *  there makes it read the whole folder, and it waits for the thread that is
 *  reading a cover). Plain C, no console headers (host test in
 *  tests/coverindex_test.c).
 */
#ifndef _COVERINDEX_H_
#define _COVERINDEX_H_

typedef struct
{
  char **names;  /* the covers without the extension, sorted */
  int count, size;
  int sorted;
} cover_index;

/* an empty index (cover_index_free makes it empty again) */
void cover_index_init(cover_index *ix);
void cover_index_free(cover_index *ix);

/* adds the cover file "Sonic (W).png" (also .jpg and .jpeg, in any case);
   other files are not added. Returns 1 if added. */
int cover_index_add(cover_index *ix, const char *filename);

/* 1 if the game file "Sonic (W).gen" has a cover: its name without the
   extension, as cover_path_ext (gx/utils/cover.h) makes it, without case */
int cover_index_has(cover_index *ix, const char *rom_name);

#endif
