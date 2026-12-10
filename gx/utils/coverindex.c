#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "coverindex.h"

void cover_index_init(cover_index *ix)
{
  memset(ix, 0, sizeof(*ix));
}

void cover_index_free(cover_index *ix)
{
  int i;
  for (i = 0; i < ix->count; i++) free(ix->names[i]);
  free(ix->names);
  cover_index_init(ix);
}

/* the length of the name without the extension: a dot inside the file name
   only (as cover_path_ext does), not one at its start */
static int stem_len(const char *name)
{
  const char *dot = strrchr(name, '.');
  const char *slash = strrchr(name, '/');
  int len = (int)strlen(name);

  if (dot && (!slash || dot > slash) && (dot != name))
    len = (int)(dot - name);
  return len;
}

int cover_index_add(cover_index *ix, const char *filename)
{
  const char *dot = strrchr(filename, '.');
  int len;
  char *copy;

  if (!dot || (dot == filename)) return 0;
  if (strcasecmp(dot, ".png") && strcasecmp(dot, ".jpg") && strcasecmp(dot, ".jpeg")) return 0;
  len = (int)(dot - filename);

  if (ix->count == ix->size)
  {
    int size = ix->size ? ix->size * 2 : 256;
    char **names = (char **)realloc(ix->names, size * sizeof(char *));
    if (!names) return 0;
    ix->names = names;
    ix->size = size;
  }
  copy = (char *)malloc(len + 1);
  if (!copy) return 0;
  memcpy(copy, filename, len);
  copy[len] = 0;
  ix->names[ix->count++] = copy;
  ix->sorted = 0;
  return 1;
}

static int compare(const void *a, const void *b)
{
  return strcasecmp(*(const char *const *)a, *(const char *const *)b);
}

int cover_index_has(cover_index *ix, const char *rom_name)
{
  char stem[1024];
  const char *key = stem;
  int len = stem_len(rom_name);

  if (len >= (int)sizeof(stem)) return 0;
  memcpy(stem, rom_name, len);
  stem[len] = 0;

  if (!ix->sorted)
  {
    if (ix->count > 1) qsort(ix->names, ix->count, sizeof(char *), compare);
    ix->sorted = 1;
  }
  return bsearch(&key, ix->names, ix->count, sizeof(char *), compare) != NULL;
}
