#pragma once
#include <cstdio>
static int checks, failures;
static void check(bool ok, const char *what) {
  ++checks;
  if (!ok) { ++failures; std::printf("FAILED %s\n", what); }
}
static int finish(const char *name) {
  std::printf("%s: %d checks, %d failed\n", name, checks, failures);
  return failures != 0;
}
