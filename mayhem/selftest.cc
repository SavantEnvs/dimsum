// Known-answer functional tests of the dimsum SIMD library (native backend),
// built with the project's NORMAL flags. Prints one "PASS name"/"FAIL name" line per test.
#include <cstdio>
#include <cstdint>
#include <cmath>

#include "dimsum.h"
#include "dimsum_x86.h"

using dimsum::NativeSimd;
static int g_fail = 0;
static void Check(const char* name, bool ok) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
  if (!ok) g_fail++;
}

template <typename T>
NativeSimd<T> Iota(T start) {
  T b[NativeSimd<T>::size()];
  for (size_t i = 0; i < NativeSimd<T>::size(); i++) b[i] = start + T(i);
  return NativeSimd<T>(b, dimsum::flags::element_aligned);
}

int main() {
  const int n = NativeSimd<int32_t>::size();
  auto a = Iota<int32_t>(1), b = Iota<int32_t>(10);
  auto s = a + b;
  bool ok = true;
  for (int i = 0; i < n; i++) ok &= s[i] == 11 + 2 * i;
  Check("add_int32", ok);

  int64_t sum = 0;
  for (int i = 0; i < n; i++) sum += 1 + i;
  Check("reduce_int32", dimsum::reduce(a) == sum);
  Check("hmin_int32", dimsum::hmin(a) == 1);
  Check("hmax_int32", dimsum::hmax(a) == n);

  NativeSimd<uint8_t> u8(uint8_t{250}), v8(uint8_t{10});
  auto sat = dimsum::add_saturated(u8, v8);
  ok = true;
  for (size_t i = 0; i < sat.size(); i++) ok &= sat[i] == 255;
  Check("add_saturated_u8", ok);
  auto wrap = u8 + v8;
  ok = true;
  for (size_t i = 0; i < wrap.size(); i++) ok &= wrap[i] == 4;
  Check("wrap_u8", ok);

  NativeSimd<float> f(2.25f);
  auto r = dimsum::sqrt(f);
  ok = true;
  for (size_t i = 0; i < r.size(); i++) ok &= std::fabs(r[i] - 1.5f) < 1e-3f;
  Check("sqrt_float", ok);

  NativeSimd<float> h(2.5f);
  auto rr = dimsum::round(h);
  ok = true;
  for (size_t i = 0; i < rr.size(); i++) ok &= rr[i] == 2.0f;  // round-to-even
  Check("round_even_float", ok);

  auto sh = (Iota<uint32_t>(1) << 3);
  ok = true;
  for (int i = 0; i < n; i++) ok &= sh[i] == uint32_t(1 + i) << 3;
  Check("shl_u32", ok);

  auto c = dimsum::cmp_lt(a, b);
  ok = true;
  for (int i = 0; i < n; i++) ok &= c[i] == ~uint32_t{0};
  Check("cmp_lt_int32", ok);

  auto d = dimsum::cmp_gt(a, b);
  ok = true;
  for (int i = 0; i < n; i++) ok &= d[i] == 0;
  Check("cmp_gt_int32", ok);

  // movemask: negative lanes set bits.
  int32_t m[NativeSimd<int32_t>::size()];
  for (int i = 0; i < n; i++) m[i] = (i % 2) ? -1 : 1;
  NativeSimd<int32_t> mv(m, dimsum::flags::element_aligned);
  int want = 0;
  for (int i = 0; i < n; i++) if (i % 2) want |= 1 << i;
  Check("movemask_int32", dimsum::x86::movemask(mv) == want);

  NativeSimd<int64_t> w = dimsum::static_simd_cast<int64_t>(Iota<double>(3.0));
  ok = true;
  for (size_t i = 0; i < w.size(); i++) ok &= w[i] == int64_t(3 + i);
  Check("cast_double_to_int64", ok);

  std::printf("TOTAL fails=%d\n", g_fail);
  return g_fail ? 1 : 0;
}
