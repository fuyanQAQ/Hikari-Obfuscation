#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

static atomic_int ready;
static atomic_int start;

__attribute__((noinline)) static const char *first(void) {
  return "shared string encryption concurrent publication";
}
__attribute__((noinline)) static const char *second(void) {
  return "shared string encryption concurrent publication";
}
static void *worker(void *unused) {
  atomic_fetch_add(&ready, 1);
  while (!atomic_load(&start)) {}
  for (int i = 0; i < 10000; ++i) {
    const char *a = first();
    const char *b = second();
    if (strlen(a) != 47 || strcmp(a, b) != 0)
      return (void *)1;
  }
  return 0;
}
int main(void) {
  pthread_t threads[8];
  for (int i = 0; i < 8; ++i)
    if (pthread_create(&threads[i], 0, worker, 0))
      return 2;
  while (atomic_load(&ready) != 8) {}
  atomic_store(&start, 1);
  for (int i = 0; i < 8; ++i) {
    void *result;
    pthread_join(threads[i], &result);
    if (result)
      return 1;
  }
  puts("shared string OK");
  return 0;
}
