#include "browsedev.h"

int bd_valid(int l_device)
{
  return (l_device == BD_SD) || (l_device == BD_USB1) || (l_device == BD_USB2) ||
         (l_device == BD_MODE_USB) || (l_device == BD_MODE_ALL);
}

int bd_start(int l_device)
{
  switch (l_device)
  {
    case BD_USB1:
    case BD_MODE_USB: return BD_USB1;
    case BD_USB2:     return BD_USB2;
    default:          return BD_SD;
  }
}

int bd_is_cycling(int l_device)
{
  return (l_device == BD_MODE_USB) || (l_device == BD_MODE_ALL);
}

int bd_next(int l_device, int current)
{
  if (l_device == BD_MODE_USB)
    return (current == BD_USB1) ? BD_USB2 : BD_USB1;
  if (l_device == BD_MODE_ALL)
  {
    if (current == BD_SD) return BD_USB1;
    if (current == BD_USB1) return BD_USB2;
    return BD_SD;
  }
  return current;
}

int bd_next_setting(int l_device)
{
  switch (l_device)
  {
    case BD_SD:       return BD_MODE_USB;
    case BD_MODE_USB: return BD_MODE_ALL;
    case BD_MODE_ALL: return BD_USB1;
    case BD_USB1:     return BD_USB2;
    default:          return BD_SD;
  }
}

const char *bd_label(int l_device)
{
  switch (l_device)
  {
    case BD_MODE_USB: return "USB";
    case BD_MODE_ALL: return "SD + USB";
    case BD_USB1:     return "USB1 only";
    case BD_USB2:     return "USB2 only";
    default:          return "SD";
  }
}
