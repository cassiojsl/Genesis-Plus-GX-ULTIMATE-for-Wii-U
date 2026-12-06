#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "browsedev.h"

int main(void)
{
  assert(bd_start(0) == 0);
  assert(bd_start(1) == 1);
  assert(bd_start(2) == 2);
  assert(bd_start(BD_MODE_USB) == BD_USB1);
  assert(bd_start(BD_MODE_ALL) == BD_SD);
  assert(bd_start(9) == BD_SD);

  assert(!bd_is_cycling(0) && !bd_is_cycling(1) && !bd_is_cycling(2));
  assert(bd_is_cycling(BD_MODE_USB) && bd_is_cycling(BD_MODE_ALL));
  assert(!bd_is_cycling(9));

  assert(bd_next(BD_MODE_USB, BD_USB1) == BD_USB2);
  assert(bd_next(BD_MODE_USB, BD_USB2) == BD_USB1);
  assert(bd_next(BD_MODE_USB, BD_SD) == BD_USB1);
  assert(bd_next(BD_MODE_ALL, BD_SD) == BD_USB1);
  assert(bd_next(BD_MODE_ALL, BD_USB1) == BD_USB2);
  assert(bd_next(BD_MODE_ALL, BD_USB2) == BD_SD);
  assert(bd_next(0, 0) == 0);
  assert(bd_next(2, 2) == 2);

  assert(bd_next_setting(0) == BD_MODE_USB);
  assert(bd_next_setting(BD_MODE_USB) == BD_MODE_ALL);
  assert(bd_next_setting(BD_MODE_ALL) == BD_USB1);
  assert(bd_next_setting(BD_USB1) == BD_USB2);
  assert(bd_next_setting(BD_USB2) == BD_SD);
  assert(bd_next_setting(9) == BD_SD);

  assert(!strcmp(bd_label(0), "SD"));
  assert(!strcmp(bd_label(BD_MODE_USB), "USB"));
  assert(!strcmp(bd_label(BD_MODE_ALL), "SD + USB"));
  assert(!strcmp(bd_label(1), "USB1 only"));
  assert(!strcmp(bd_label(2), "USB2 only"));
  assert(!strcmp(bd_label(9), "SD"));

  assert(bd_valid(0) && bd_valid(1) && bd_valid(2) && bd_valid(4) && bd_valid(5));
  assert(!bd_valid(3) && !bd_valid(6) && !bd_valid(255));

  printf("device_test: all passed\n");
  return 0;
}
