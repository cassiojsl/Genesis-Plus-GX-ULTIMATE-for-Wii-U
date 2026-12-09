/****************************************************************************
 *  coverdl.h
 *
 *  Wii U: Options > Menu > Download Covers, the box arts of the games from
 *  the libretro-thumbnails repositories on GitHub.
 ****************************************************************************/

#ifndef _COVERDL_H_
#define _COVERDL_H_

#ifdef HW_WUP
#include "gui.h"
extern void coverdl_run(gui_menu *parent);
#endif

#endif
