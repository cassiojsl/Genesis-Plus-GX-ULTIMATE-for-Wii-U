/* host test: gcc -Igx/utils tests/romext_test.c gx/utils/romext.c */
#include <stdio.h>
#include "romext.h"

enum { MD, CD, MS, GG, SG, X32 };
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void)
{
  CHECK(romext_match(MD, "Sonic The Hedgehog (USA, Europe).md"));
  CHECK(romext_match(MD, "Sonic.GEN"));
  CHECK(romext_match(MD, "game.bin"));
  CHECK(romext_match(MD, "game.zip"));
  CHECK(!romext_match(MD, "Knuckles' Chaotix (Japan, USA) (En).32x"));
  CHECK(!romext_match(MD, "game.cue"));

  CHECK(romext_match(X32, "Knuckles' Chaotix (Japan, USA) (En).32x"));
  CHECK(romext_match(X32, "game.bin"));
  CHECK(romext_match(X32, "game.ZIP"));
  CHECK(!romext_match(X32, "Sonic.md"));
  CHECK(!romext_match(X32, "Sonic.gen"));
  CHECK(!romext_match(X32, "Sonic.smd"));

  CHECK(romext_match(CD, "Sonic CD (USA).cue"));
  CHECK(romext_match(CD, "game.chd"));
  CHECK(romext_match(CD, "game.iso"));
  CHECK(!romext_match(CD, "Sonic CD (USA) (Track 01).bin"));

  CHECK(romext_match(MS, "Alex Kidd.sms"));
  CHECK(!romext_match(MS, "Sonic.gg"));
  CHECK(romext_match(GG, "Sonic.gg"));
  CHECK(!romext_match(GG, "Alex Kidd.sms"));
  CHECK(romext_match(SG, "game.sg"));
  CHECK(romext_match(SG, "game.sc"));

  CHECK(!romext_match(MD, "readme"));
  CHECK(!romext_match(MD, "notes.txt"));
  CHECK(!romext_match(MD, "file."));
  CHECK(!romext_match(MD, "file.mdxxx"));
  CHECK(!romext_match(MD, "mdbin"));
  CHECK(!romext_match(6, "game.md"));
  CHECK(!romext_match(-1, "game.md"));
  CHECK(!romext_match(MD, NULL));

  printf(fails ? "romext_test: %d failed\n" : "romext_test: all passed\n", fails);
  return fails != 0;
}
