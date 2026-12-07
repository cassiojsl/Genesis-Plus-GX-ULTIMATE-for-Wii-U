#include <assert.h>
#include <stdio.h>
#include "autoinput.h"

int main(void)
{
  ai_dev out;
  ai_dev gp = { 4, 0 }, wm0 = { 1, 0 }, wm1 = { 1, 1 }, cl0 = { 3, 0 }, nk0 = { 2, 0 };

  /* conflicts: same device on the same port, the GamePad once, Wiimote and Wiimote + Nunchuk share a Wiimote */
  assert(ai_conflict(1, 0, 1, 0) == 1);
  assert(ai_conflict(1, 0, 1, 1) == 0);
  assert(ai_conflict(4, 0, 4, 0) == 1);
  assert(ai_conflict(1, 2, 2, 2) == 1);
  assert(ai_conflict(2, 2, 1, 2) == 1);
  assert(ai_conflict(1, 2, 3, 2) == 0);   /* Classic Controller with the same Wiimote is fine */
  assert(ai_conflict(0, 0, 0, 1) == 0);
  assert(ai_conflict(0, 0, 1, 0) == 0);

  /* first candidate that does not conflict, in order */
  {
    ai_dev cands[3];
    ai_dev used[1];
    cands[0] = gp; cands[1] = wm0; cands[2] = wm1;

    assert(ai_pick(cands, 3, used, 0, &out) == 1 && out.device == 4);
    used[0] = gp;
    assert(ai_pick(cands, 3, used, 1, &out) == 1 && out.device == 1 && out.port == 0);
    used[0] = wm0;
    assert(ai_pick(cands, 3, used, 1, &out) == 1 && out.device == 4);   /* GamePad first */

    /* players without a device (device -1) use nothing */
    used[0].device = -1; used[0].port = 0;
    assert(ai_pick(cands, 3, used, 1, &out) == 1 && out.device == 4);

    /* nothing connected */
    assert(ai_pick(cands, 0, used, 1, &out) == 0);
  }

  /* everything taken */
  {
    ai_dev cands[2];
    ai_dev used[2];
    cands[0] = cl0; cands[1] = nk0;
    used[0] = cl0; used[1] = nk0;
    assert(ai_pick(cands, 2, used, 2, &out) == 0);
  }

  printf("autoinput_test: all passed\n");
  return 0;
}
