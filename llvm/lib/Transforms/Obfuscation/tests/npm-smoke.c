#include <stdio.h>

__attribute__((noinline)) int calculate(int value) {
  switch (value & 3) {
  case 0: return value + 7;
  case 1: return value * 3;
  case 2: return value ^ 19;
  default: return value - 4;
  }
}

int main(void) {
  int total = 0;
  for (int i = 0; i < 64; ++i)
    total += calculate(i);
  printf("%d\n", total);
  return 0;
}
