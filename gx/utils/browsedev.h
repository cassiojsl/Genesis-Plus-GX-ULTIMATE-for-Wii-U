/*
 *  Where the ROM browser looks (Wii U): the "ROM Load Device" setting and the
 *  place the device button of the browser moves to. Plain C (host test in
 *  tests/device_test.c). Values are the ones stored in config.l_device.
 */
#ifndef _BROWSEDEV_H_
#define _BROWSEDEV_H_

#define BD_SD        0   /* SD card only */
#define BD_USB1      1   /* USB1 only (the old "USB" value) */
#define BD_USB2      2   /* USB2 only */
#define BD_MODE_USB  4   /* USB1 and USB2, the browser button switches */
#define BD_MODE_ALL  5   /* SD, USB1 and USB2, the browser button switches */

/* 1 if l_device is one of the values above */
int bd_valid(int l_device);

/* the place (BD_SD, BD_USB1, BD_USB2) the browser opens on */
int bd_start(int l_device);

/* 1 if the browser button switches the place */
int bd_is_cycling(int l_device);

/* the place after current for the browser button */
int bd_next(int l_device, int current);

/* next value of the setting: SD, USB, SD + USB, USB1 only, USB2 only */
int bd_next_setting(int l_device);

/* label of the setting */
const char *bd_label(int l_device);

#endif
