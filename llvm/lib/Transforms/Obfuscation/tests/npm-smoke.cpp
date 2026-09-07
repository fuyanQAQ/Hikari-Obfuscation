#include <cstdio>
#include <stdexcept>

struct Base {
  virtual int calculate(int value) const = 0;
  virtual ~Base() = default;
};

struct Derived : Base {
  int calculate(int value) const override {
    if (value < 0)
      throw std::runtime_error("negative");
    return value * 3 + 7;
  }
};

template <typename T> __attribute__((noinline)) T identity(T value) {
  return value;
}

__attribute__((noinline)) int invoke(const Base &base, int value) {
  return base.calculate(value);
}

int main() {
  Derived object;
  int total = 0;
  for (int i = 0; i < 64; ++i)
    total += invoke(object, identity(i));
  try {
    invoke(object, -1);
    std::puts("missing exception");
  } catch (const std::runtime_error &) {
    std::puts("caught");
  }
  std::printf("%d\n", total);
}
