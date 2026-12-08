#include "autoinput.h"

int ai_conflict(int d1, int p1, int d2, int p2)
{
  if ((d1 < 0) || (d2 < 0))
    return 0;
  if ((d1 == 4) && (d2 == 4))
    return 1;
  if (p1 != p2)
    return 0;
  if (d1 == d2)
    return 1;
  /* Wiimote and Wiimote + Nunchuk are the same Wiimote */
  return ((d1 * d2) == 2) ? 1 : 0;
}

int ai_pick(const ai_dev *cands, int ncand, const ai_dev *used, int nused, ai_dev *out)
{
  int i, j;

  for (i = 0; i < ncand; i++)
  {
    int free_ = 1;
    for (j = 0; j < nused; j++)
    {
      if (ai_conflict(cands[i].device, cands[i].port, used[j].device, used[j].port))
      {
        free_ = 0;
        break;
      }
    }
    if (free_)
    {
      *out = cands[i];
      return 1;
    }
  }
  return 0;
}
