#include "browsedev.h"

int bd_valid(int l_device)
{
  return (l_device == BD_SD) || (l_device == BD_USB) || (l_device == BD_MODE_ALL);
}

int bd_start(int l_device)
{
  return (l_device == BD_USB) ? BD_USB : BD_SD;
}

int bd_is_cycling(int l_device)
{
  return (l_device == BD_MODE_ALL);
}

int bd_next(int l_device, int current)
{
  if (l_device == BD_MODE_ALL)
    return (current == BD_SD) ? BD_USB : BD_SD;
  return current;
}

int bd_next_setting(int l_device)
{
  switch (l_device)
  {
    case BD_SD:  return BD_USB;
    case BD_USB: return BD_MODE_ALL;
    default:     return BD_SD;
  }
}

const char *bd_label(int l_device)
{
  switch (l_device)
  {
    case BD_USB:      return "USB";
    case BD_MODE_ALL: return "SD + USB";
    default:          return "SD";
  }
}
