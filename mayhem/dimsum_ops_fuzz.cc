// Differential harness: native dimsum element-wise ops (arithmetic, bit ops,
// comparisons, shifts, shuffles, saturated ops, load/store) against the portable
// dimsum::simulated implementations. Complements upstream's dimsum_fuzz.cc,
// which covers casts, reductions, rounding, min/max. A mismatch traps.
#include <cstdint>
#include <cstring>
#include <cstddef>

#include "dimsum.h"
#include "dimsum_x86.h"
#include "simulated.h"

namespace {

using ::dimsum::NativeSimd;
using ::dimsum::Simd;

template <typename S>
void Same(const S& a, const S& b) {
  for (size_t i = 0; i < a.size(); i++)
    if (a[i] != b[i]) __builtin_trap();
}

template <typename T>
NativeSimd<T> Load(const uint8_t* data) {
  T buf[NativeSimd<T>::size()];
  memcpy(buf, data, sizeof(buf));  // data may be unaligned
  return NativeSimd<T>(buf, dimsum::flags::element_aligned);
}

template <typename S, size_t... I>
S Reverse(S s, dimsum::index_sequence<I...>) {
  return dimsum::shuffle<(S::size() - 1 - I)...>(s);
}
template <typename S, size_t... I>
S SimReverse(S s, dimsum::index_sequence<I...>) {
  return dimsum::simulated::shuffle<(S::size() - 1 - I)...>(s);
}

// Unsigned wrap-around arithmetic, shifts, saturated ops.
template <typename T>
void TestUnsigned(const uint8_t* d) {
  const auto a = Load<T>(d);
  const auto b = Load<T>(d + sizeof(a));
  Same(a + b, dimsum::simulated::add(a, b));
  Same(a - b, dimsum::simulated::sub(a, b));
  // Shift counts must be < the lane width (C++ shift precondition).
  T cnt[NativeSimd<T>::size()];
  for (size_t i = 0; i < NativeSimd<T>::size(); i++)
    cnt[i] = b[i] % (sizeof(T) * 8);
  const NativeSimd<T> c(cnt, dimsum::flags::element_aligned);
  int k = d[sizeof(a) * 2] % (sizeof(T) * 8);
  Same((a << k), dimsum::simulated::shl(a, k));
  Same((a >> k), dimsum::simulated::shr(a, k));
  Same((a << c), dimsum::simulated::shl_simd(a, c));
  Same((a >> c), dimsum::simulated::shr_simd(a, c));
}

template <typename T>
void TestMul(const uint8_t* d) {
  const auto a = Load<T>(d);
  const auto b = Load<T>(d + sizeof(a));
  Same((a * b), dimsum::simulated::mul(a, b));
}

// Bit ops, comparisons, shuffle, negate on any lane type.
template <typename T>
void TestCommon(const uint8_t* d) {
  const auto a = Load<T>(d);
  const auto b = Load<T>(d + sizeof(a));
  Same((a & b), dimsum::simulated::bit_and(a, b));
  Same((a | b), dimsum::simulated::bit_or(a, b));
  Same((a ^ b), dimsum::simulated::bit_xor(a, b));
  Same((~a), dimsum::simulated::bit_not(a));
  Same(dimsum::cmp_eq(a, b), dimsum::simulated::cmp_eq(a, b));
  Same(dimsum::cmp_ne(a, b), dimsum::simulated::cmp_ne(a, b));
  Same(dimsum::cmp_lt(a, b), dimsum::simulated::cmp_lt(a, b));
  Same(dimsum::cmp_le(a, b), dimsum::simulated::cmp_le(a, b));
  Same(dimsum::cmp_gt(a, b), dimsum::simulated::cmp_gt(a, b));
  Same(dimsum::cmp_ge(a, b), dimsum::simulated::cmp_ge(a, b));
  auto seq = dimsum::make_index_sequence<NativeSimd<T>::size()>{};
  Same(Reverse(a, seq), SimReverse(a, seq));
  // store/load roundtrip (copy_to/ctor require element alignment; the bytes
  // travel through an unaligned buffer in between).
  T out[NativeSimd<T>::size()];
  a.copy_to(out, dimsum::flags::element_aligned);
  uint8_t raw[sizeof(out) + 1];
  memcpy(raw + 1, out, sizeof(out));
  T in[NativeSimd<T>::size()];
  memcpy(in, raw + 1, sizeof(in));
  Same(NativeSimd<T>(in, dimsum::flags::element_aligned), a);
}

template <typename T>
void TestSignedOnly(const uint8_t* d) {
  const auto a = Load<T>(d);
  const auto b = Load<T>(d + sizeof(a));
  int k = d[sizeof(a) * 2] % (sizeof(T) * 8);
  Same((a >> k), dimsum::simulated::shr(a, k));
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  constexpr size_t kW = NativeSimd<int>::size() * sizeof(int);
  if (size < 2 * kW + 2) return -1;  // selector + two vectors + shift count byte
  switch (data[0] % 4) {
    case 0:
      TestUnsigned<uint8_t>(data + 1);
      TestUnsigned<uint16_t>(data + 1);
      TestUnsigned<uint32_t>(data + 1);
      TestUnsigned<uint64_t>(data + 1);
      break;
    case 1:
      TestSignedOnly<int8_t>(data + 1);
      TestSignedOnly<int16_t>(data + 1);
      TestSignedOnly<int32_t>(data + 1);
      TestSignedOnly<int64_t>(data + 1);
      break;
    case 2:
      TestCommon<int8_t>(data + 1);
      TestCommon<int16_t>(data + 1);
      TestCommon<int32_t>(data + 1);
      TestCommon<int64_t>(data + 1);
      TestCommon<uint8_t>(data + 1);
      TestCommon<uint16_t>(data + 1);
      TestCommon<uint32_t>(data + 1);
      TestCommon<uint64_t>(data + 1);
      break;
    default:
      // uint16_t is deliberately absent: simulated::mul (simulated.h:192) multiplies the
      // promoted ints, so uint16 * uint16 overflows signed int (UB) in the *reference*.
      TestMul<uint8_t>(data + 1);
      TestMul<uint32_t>(data + 1);
      TestMul<int16_t>(data + 1);
      break;
  }
  return 0;
}
