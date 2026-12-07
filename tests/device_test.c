#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "browsedev.h"

int main(void)
{
  assert(bd_start(BD_SD) == BD_SD);
  assert(bd_start(BD_USB) == BD_USB);
  assert(bd_start(BD_MODE_ALL) == BD_SD);
  assert(bd_start(9) == BD_SD);
  assert(bd_start(2) == BD_SD);   /* values of an older test build */
  assert(bd_start(4) == BD_SD);

  assert(!bd_is_cycling(BD_SD) && !bd_is_cycling(BD_USB));
  assert(bd_is_cycling(BD_MODE_ALL));
  assert(!bd_is_cycling(4) && !bd_is_cycling(9));

  assert(bd_next(BD_MODE_ALL, BD_SD) == BD_USB);
  assert(bd_next(BD_MODE_ALL, BD_USB) == BD_SD);
  assert(bd_next(BD_SD, BD_SD) == BD_SD);
  assert(bd_next(BD_USB, BD_USB) == BD_USB);

  assert(bd_next_setting(BD_SD) == BD_USB);
  assert(bd_next_setting(BD_USB) == BD_MODE_ALL);
  assert(bd_next_setting(BD_MODE_ALL) == BD_SD);
  assert(bd_next_setting(9) == BD_SD);

  assert(!strcmp(bd_label(BD_SD), "SD"));
  assert(!strcmp(bd_label(BD_USB), "USB"));
  assert(!strcmp(bd_label(BD_MODE_ALL), "SD + USB"));
  assert(!strcmp(bd_label(9), "SD"));

  assert(bd_valid(0) && bd_valid(1) && bd_valid(5));
  assert(!bd_valid(2) && !bd_valid(3) && !bd_valid(4) && !bd_valid(255));

  printf("device_test: all passed\n");
  return 0;
}
