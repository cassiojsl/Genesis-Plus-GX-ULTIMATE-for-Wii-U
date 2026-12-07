/*
 *  Automatic choice of a controller (Wii U): which connected controller can
 *  replace one that is not connected, without taking one another player uses.
 *  Plain C (host test in tests/autoinput_test.c).
 *
 *  device is the one of config.input[].device: 0 GameCube pad, 1 Wiimote,
 *  2 Wiimote + Nunchuk, 3 Classic Controller, 4 Wii U GamePad; -1 none.
 */
#ifndef _AUTOINPUT_H_
#define _AUTOINPUT_H_

typedef struct
{
  int device;
  int port;
} ai_dev;

/* 1 if the two cannot be used by two players: the same controller, or a
   Wiimote and a Wiimote + Nunchuk on the same port; the GamePad is one */
int ai_conflict(int d1, int p1, int d2, int p2);

/* the first of the connected controllers (in order of preference) that does
   not conflict with any of the controllers already in use; entries of used
   with device -1 are ignored. Returns 1 and sets *out, or 0 */
int ai_pick(const ai_dev *cands, int ncand, const ai_dev *used, int nused, ai_dev *out);

#endif
