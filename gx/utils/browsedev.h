/*
 *  Where the ROM browser looks (Wii U): the "ROM Load Device" setting and the
 *  place the device button of the browser moves to. Plain C (host test in
 *  tests/device_test.c). Values are the ones stored in config.l_device.
 */
#ifndef _BROWSEDEV_H_
#define _BROWSEDEV_H_

#define BD_SD        0   /* SD card only */
#define BD_USB       1   /* the USB drive only (the one the app can read: FAT) */
#define BD_MODE_ALL  5   /* SD and USB, the browser button switches */

/* 1 if l_device is one of the values above */
int bd_valid(int l_device);

/* the place (BD_SD or BD_USB) the browser opens on */
int bd_start(int l_device);

/* 1 if the browser button is shown (and switches the place) */
int bd_is_cycling(int l_device);

/* the place after current for the browser button */
int bd_next(int l_device, int current);

/* next value of the setting: SD, USB, SD + USB */
int bd_next_setting(int l_device);

/* label of the setting */
const char *bd_label(int l_device);

#endif
