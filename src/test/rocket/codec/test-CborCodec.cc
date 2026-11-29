// test-CborCodec.cc

#include "rocket-test/rocket-test.h"

#include "rocket/bimap-format.h"
#include "rocket/enum-format.h"
#include "rocket/int128-format.h"
#include "rocket/chrono/chrono-format.h"
#include "rocket/codec/CborCodec.h"
#include "rocket/log/log.h"
#include "rocket/math/Interval-format.h"
#include "rocket/reflect/reflect.h"
#include "rocket/reflect/reflect-format.h"
#include "rocket/unicode/unicode-format.h"

#include <fmt/ostream.h>
#include <fmt/std.h>

using namespace rocket::codec;
using namespace rocket::codec::internal::cbor;

#define MODULE rocketCodecCborCodec

// `MyStruct` -----------------------------------------------------------------------------------------------

struct MyStruct {
  i32 ärger = 0;
  bool ökonom = false;
  string übermut;
  vector<i32> vec {}; // NOLINT

  ROCKET_REFLECT_MEMBERS(MyStruct, Index, (ärger)(ökonom)(übermut)(vec));

  ROCKET_REFLECT_MEMBERS(MyStruct, Three, (ärger)(ökonom)(übermut));
};

ROCKET_REFLECT_MEMBERS_DECLARE(, MyStruct, Index); // NOLINT(*-internal-linkage)
ROCKET_REFLECT_MEMBERS_DEFINE(, MyStruct, Index);

namespace {

// Local variables ------------------------------------------------------------------------------------------

const CborCodec cborCodec;

// Local CBOR functions -------------------------------------------------------------------------------------

CborItem<pair<u32, u32>> makeCborItemArray();

CborItem<pair<u32, u32>>
makeCborItemArray() {
  auto array = CborItem<pair<u32, u32>>(cbor_new_definite_array(2));
  auto item0 = CborItem<i32>(cbor_build_uint32(42));
  ROCKET_EXPECT(cbor_array_push(array.ptr(), item0.ptr()));
  auto item1 = CborItem<u32>(cbor_build_uint32(43));
  ROCKET_EXPECT(cbor_array_push(array.ptr(), item1.ptr()));

  EXPECT_EQ(cbor_refcount(array.ptr()), 1);
  EXPECT_EQ(cbor_refcount(item0.ptr()), 2);
  EXPECT_EQ(cbor_refcount(item1.ptr()), 2);

  return array;
}

CborItem<u8>
someFuncReturningCborItem() {
  return CborItem<u8>(cbor_build_uint8(42));
}

// Local functions ------------------------------------------------------------------------------------------

template<typename T>
[[nodiscard]] DecodeResult<T>
decode(const vector<u8>& cbor) {
  return cborCodec.decode<T>(cbor);
}

// Local test functions -------------------------------------------------------------------------------------

template<typename T>
void
testCharacter(const T& val) {
  const auto result = cborCodec.decode<T>(cborCodec.encode(val));
  if (not result.has_value()) {
    ROCKET_FAIL("cannot decode character at position {}: {}\n",
      result.error().position, result.error().message);
  }
  EXPECT_EQ(static_cast<typename T::View>(result.value()), static_cast<typename T::View>(val));
}

template<typename T>
void
testHourMinuteSecond(const T& val) {
  const auto result = cborCodec.decode<T>(cborCodec.encode(val));
  if (not result.has_value()) {
    ROCKET_FAIL(
      "cannot decode hour, minute, and second {} at position {}: {}\n",
      val.to_duration().count(),
      result.error().position,
      result.error().message);
  }
  EXPECT_EQ(result.value().to_duration(), val.to_duration());
}

template<typename T>
void
testRoundtrip(const T& val) { // NOLINT(*-complexity)
  const vector<u8> cbor = cborCodec.encode(val);

  const auto result = cborCodec.decode<T>(cbor);
  if (not result.has_value()) {
    const auto& error = result.error();
    if constexpr (std::same_as<T, std::u32string> || std::same_as<T, std::u32string_view>) {
      std::string utf8(unicode::ConvertTo<char>::apply(val));
      ROCKET_FAIL("cannot decode value \"{}\" at position {}: {}\n",
        utf8, error.position, error.message);
    } else if constexpr (std::same_as<T, char32>) {
      ROCKET_FAIL("cannot decode value {} at position {}: {}\n",
        static_cast<u32>(val), error.position, error.message);
    } else if constexpr (not fmt::is_formattable<T>::value) {
      ROCKET_FAIL("cannot decode value {} at position {}: {}\n",
        fmt::streamed(val), error.position, error.message);
    } else {
      ROCKET_FAIL("cannot decode value {} at position {}: {}\n",
        val, error.position, error.message);
    }
  }
  const T& decodedVal = result.value();

  if constexpr (IsFloat<T>) {
    if (std::isnan(val)) {
      EXPECT_TRUE(std::isnan(decodedVal));
    } else {
      EXPECT_EQ(decodedVal, val);
    }
  } else {
    EXPECT_EQ(decodedVal, val);
  }
}

void
testTimeZone(TimeZone zone) {
  const auto result = cborCodec.decode<TimeZone>(cborCodec.encode(zone));
  if (not result.has_value()) {
    ROCKET_FAIL("cannot decode time zone \"{}\" at position {}: {}\n",
      zone->name(), result.error().position, result.error().message);
  }
  EXPECT_EQ(result.value(), zone);
}

void
testVarRefs() {
  int a = 0;
  int b = 1;
  int c = 2;
  const auto refs = ROCKET_REFLECT_VARS((a)(b)(c));

  const auto decoded = cborCodec.decode<tuple<int, int, int>>(cborCodec.encode(refs));
  if (not decoded.has_value()) {
    ROCKET_FAIL("cannot decode variable references at position {}: {}\n",
      decoded.error().position, decoded.error().message);
  }
  EXPECT_EQ(decoded.value(), (tuple<int, int, int> { 0, 1, 2 }));

  const auto one = cborCodec.decode<int>(cborCodec.encode(std::get<1>(refs)));
  if (not one.has_value()) {
    ROCKET_FAIL("cannot decode variable reference at position {}: {}\n",
      one.error().position, one.error().message);
  }
  EXPECT_EQ(one.value(), 1);
}

template<typename T>
void
testZonedTime(const T& val) {
  const auto result = cborCodec.decode<T>(cborCodec.encode(val));
  if (not result.has_value()) {
    ROCKET_FAIL("cannot decode zoned time at position {}: {}\n",
      result.error().position, result.error().message);
  }
  EXPECT_EQ(result.value(), val);
}

} // namespace

// Tests ====================================================================================================

// `CborItem` -----------------------------------------------------------------------------------------------

TEST(MODULE, CborItemAsReturnValue) {
  auto item = someFuncReturningCborItem();
  EXPECT_EQ(cbor_refcount(item.ptr()), 1);
}

TEST(MODULE, CborItemArrayAsReturnValue) {
  {
    auto array = makeCborItemArray();
    EXPECT_EQ(cbor_refcount(array.ptr()), 1);
    auto item0 = CborItem<u32>(cbor_array_get(array.ptr(), 0));
    EXPECT_EQ(cbor_refcount(item0.ptr()), 2);
    auto item1 = CborItem<u32>(cbor_array_get(array.ptr(), 1));
    EXPECT_EQ(cbor_refcount(item1.ptr()), 2);
  }

  nio::out.println("end of CborCodec.CborItemArray");
}

// `CborCodec` ----------------------------------------------------------------------------------------------

TEST(MODULE, Bool) {
  testRoundtrip(false);
  testRoundtrip(true);
}

TEST(MODULE, Char) {
  testRoundtrip('a');
  testRoundtrip('\x00');
  testRoundtrip('\x7f');
  testRoundtrip('\xff');

  testRoundtrip(U'a');
  testRoundtrip(U'€');
}

TEST(MODULE, Enum) {
  testRoundtrip(log::LogLevel::info);
  testRoundtrip<log::LogLevel>(static_cast<log::LogLevel>(-1)); // NOLINT
}

TEST(MODULE, Integer) {
  testRoundtrip(100_i8);
  testRoundtrip(100_u8);

  testRoundtrip(1000_i16);
  testRoundtrip(1000_u16);

  testRoundtrip(100000_i32);
  testRoundtrip(100000_u32);


  testRoundtrip(1000000000_i64);
  testRoundtrip(1000000000_u64);

  testRoundtrip(static_cast<i8>(-1));
  testRoundtrip(static_cast<i16>(-1000));
  testRoundtrip(static_cast<i32>(-100000));
  testRoundtrip(static_cast<i64>(-1000000000));

  testRoundtrip(numeric_limits<i8>::min());
  testRoundtrip(numeric_limits<i8>::max());
  testRoundtrip(numeric_limits<u8>::max());
  testRoundtrip(numeric_limits<i16>::min());
  testRoundtrip(numeric_limits<u16>::max());
  testRoundtrip(numeric_limits<i32>::min());
  testRoundtrip(numeric_limits<u32>::max());
  testRoundtrip(numeric_limits<i64>::min());
  testRoundtrip(numeric_limits<i64>::max());
  testRoundtrip(numeric_limits<u64>::max());
}

TEST(MODULE, Integer128) {
  testRoundtrip(numeric_limits<i128>::min());
  testRoundtrip(numeric_limits<i128>::max());
  testRoundtrip(numeric_limits<u128>::max());
  testRoundtrip(340282366920938463463374607431768211455_u128);
  testRoundtrip(-1_i128);
  testRoundtrip(-18446744073709551616_i128); // -2^64, still a negative integer
  testRoundtrip(-18446744073709551617_i128); // -2^64 - 1, a bignum
  testRoundtrip(18446744073709551616_u128); // 2^64, a bignum
}

TEST(MODULE, IntegerEncoding) {
  // Shortest encoding, negative integers as major type 1 (RFC 8949)
  EXPECT_EQ(cborCodec.encode(0_i32), (vector<u8> { 0x00 }));
  EXPECT_EQ(cborCodec.encode(23_i32), (vector<u8> { 0x17 }));
  EXPECT_EQ(cborCodec.encode(24_i32), (vector<u8> { 0x18, 0x18 }));
  EXPECT_EQ(cborCodec.encode(1000_u64), (vector<u8> { 0x19, 0x03, 0xE8 }));
  EXPECT_EQ(cborCodec.encode(static_cast<i32>(-1)), (vector<u8> { 0x20 }));
  EXPECT_EQ(cborCodec.encode(static_cast<i8>(-24)), (vector<u8> { 0x37 }));
  EXPECT_EQ(cborCodec.encode(static_cast<i8>(-25)), (vector<u8> { 0x38, 0x18 }));
  EXPECT_EQ(cborCodec.encode(static_cast<i64>(-500)), (vector<u8> { 0x39, 0x01, 0xF3 }));
  EXPECT_EQ(
    cborCodec.encode(numeric_limits<i64>::min()),
    (vector<u8> { 0x3B, 0x7F, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }));
  EXPECT_EQ(
    cborCodec.encode(numeric_limits<u64>::max()),
    (vector<u8> { 0x1B, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }));

  // 128-bit values: integers within the 64-bit range, bignums beyond
  EXPECT_EQ(cborCodec.encode(5_u128), (vector<u8> { 0x05 }));
  EXPECT_EQ(cborCodec.encode(-1_i128), (vector<u8> { 0x20 }));
  EXPECT_EQ(
    cborCodec.encode(-18446744073709551616_i128),
    (vector<u8> { 0x3B, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }));
  EXPECT_EQ(
    cborCodec.encode(18446744073709551616_u128),
    (vector<u8> { 0xC2, 0x49, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 }));
  EXPECT_EQ(
    cborCodec.encode(-18446744073709551617_i128),
    (vector<u8> { 0xC3, 0x49, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 }));

  // Characters are unsigned
  EXPECT_EQ(cborCodec.encode('\xff'), (vector<u8> { 0x18, 0xFF }));
  EXPECT_EQ(cborCodec.encode(U'€'), (vector<u8> { 0x19, 0x20, 0xAC }));

  // Negative durations and time points are negative integers
  EXPECT_EQ(cborCodec.encode(std::chrono::hours(-6)), (vector<u8> { 0x25 }));
}

TEST(MODULE, IntegerDecoding) {
  EXPECT_EQ(decode<i32>({ 0x20 }), -1);
  EXPECT_EQ(decode<i8>({ 0x38, 0x7F }), numeric_limits<i8>::min());
  EXPECT_EQ(decode<i8>({ 0x18, 0x7F }), numeric_limits<i8>::max());

  // Any encoding width is accepted
  EXPECT_EQ(decode<u8>({ 0x1B, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01 }), 1_u8);
  EXPECT_EQ(decode<i64>({ 0x05 }), 5_i64);

  // Bignums are accepted, even for small values and with leading zeros
  EXPECT_EQ(decode<u64>({ 0xC2, 0x41, 0x05 }), 5_u64);
  EXPECT_EQ(decode<i32>({ 0xC3, 0x42, 0x00, 0x05 }), -6);
  EXPECT_EQ(
    decode<i128>({ 0x3B, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }),
    -18446744073709551616_i128);
}

TEST(MODULE, IntegerInvalid) {
  // `expected` only selects the type to decode
  const auto expectFailure = [](
    const vector<u8>& cbor,
    const auto& expected,
    string_view message, u64 position) {
    const auto result = decode<std::remove_cvref_t<decltype(expected)>>(cbor);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().message, message);
    EXPECT_EQ(result.error().position, position);
  };
  constexpr string_view OUT_OF_RANGE = "integer value out of range";

  expectFailure({ 0x20 }, u32(), OUT_OF_RANGE, 0); // -1
  expectFailure({ 0x18, 0x80 }, i8(), OUT_OF_RANGE, 0); // 128
  expectFailure({ 0x38, 0x80 }, i8(), OUT_OF_RANGE, 0); // -129
  expectFailure({ 0x19, 0x01, 0x00 }, u8(), OUT_OF_RANGE, 0); // 256
  expectFailure({ 0x3B, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }, i64(), OUT_OF_RANGE, 0); // -2^64
  expectFailure({ 0xC3, 0x41, 0x05 }, u128(), OUT_OF_RANGE, 0); // -6
  expectFailure( // 2^128
    {
      0xC2, 0x51, 0x01,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    },
    u128(), OUT_OF_RANGE, 0);
  expectFailure({ 0x61, 'a' }, i32(), "expected an integer value", 0);
  expectFailure({ 0xC4, 0x41, 0x05 }, i32(), "expected an integer value", 0); // Tag 4 is no bignum

  // Positions: the third byte holds 200, which is out of range for `i8`
  expectFailure({ 0x82, 0x01, 0x18, 0xC8 }, vector<i8>(), OUT_OF_RANGE, 2);
  // The bignum takes two items, the tag and its byte string, so the position of -1 must still be right
  expectFailure({ 0x82, 0xC2, 0x41, 0x05, 0x20 }, vector<u128>(), OUT_OF_RANGE, 4);

  // Characters
  expectFailure({ 0x19, 0x01, 0x00 }, char(), "expected a character", 0);
  expectFailure({ 0x20 }, char32(), "expected a character", 0);
}

TEST(MODULE, Float) {
  testRoundtrip(1.0_f32);
  testRoundtrip(numeric_limits<f32>::min());
  testRoundtrip(numeric_limits<f32>::max());
  testRoundtrip(numeric_limits<f32>::infinity());
  testRoundtrip(numeric_limits<f32>::quiet_NaN());
  testRoundtrip(numeric_limits<f32>::signaling_NaN());

  testRoundtrip(1.0_f64);
  testRoundtrip(numeric_limits<f64>::min());
  testRoundtrip(numeric_limits<f64>::max());
  testRoundtrip(numeric_limits<f64>::infinity());
  testRoundtrip(numeric_limits<f64>::quiet_NaN());
  testRoundtrip(numeric_limits<f64>::signaling_NaN());
}

TEST(MODULE, Pointer) {
  testRoundtrip(reinterpret_cast<void*>(0x12345678));
  testRoundtrip(reinterpret_cast<void*>(0x1234567890abcdef));
}

TEST(MODULE, String) {
  testRoundtrip("abc € 🧑‍🌾"s);
  testRoundtrip("abc € 🧑‍🌾"sv);

  testRoundtrip(U"abc € 🧑‍🌾"s);
  testRoundtrip(U"abc € 🧑‍🌾"sv);
}

TEST(MODULE, Optional) {
  testRoundtrip(std::optional<u32> {});
  testRoundtrip(std::optional<u32>(42));

  testRoundtrip(std::optional<string> {});
  testRoundtrip(std::optional<string>("What is the answer?"));
}

TEST(MODULE, Tuple) {
  testRoundtrip(make_pair(42, "answer"));

  testRoundtrip(make_tuple());
  testRoundtrip(make_tuple(1, 2, 3));
  testRoundtrip(make_tuple("answer"s, 42));
  testRoundtrip(make_tuple("answer"sv, 42, true));
}

TEST(MODULE, List) {
  testRoundtrip((array<i32, 0> {}));
  testRoundtrip((array<i32, 3> { 1, 2, 3 }));

  testRoundtrip(list<i32> { 1, 2, 3 });

  testRoundtrip(vector<i32> {});
  testRoundtrip(vector<i32> { 1, 2, 3 });
  testRoundtrip(vector<vector<i32>> { { 1, 2, 3 }, { 4, 5, 6 } });
  testRoundtrip(vector<string> { "alpha"s, "beta"s });
}

TEST(MODULE, Set) {
  testRoundtrip(set<i32> {});
  testRoundtrip(set<i32> { 1, 2, 2, 3 });
  testRoundtrip(set<string> { "alpha"s, "beta"s });

  testRoundtrip(unordered_set<i32> {});
  testRoundtrip(unordered_set<i32> { 3, 2, 1 });
}

TEST(MODULE, Map) {
  testRoundtrip(map<i32, i32> {});
  testRoundtrip(map<i32, i32> { { 1, 2 }, { 2, 3 }, { 3, 4 } });
  testRoundtrip(map<string, i32> { { "alpha"s, 1 }, { "beta"s, 2 }, { "gamma"s, 3 } });

  testRoundtrip(unordered_map<i32, string> {});
  testRoundtrip(unordered_map<string, i32> { { "alpha"s, 1 }, { "beta"s, 2 } });
}

TEST(MODULE, Bimap) {
  testRoundtrip(bimap<i32, i32> {});
  testRoundtrip(make_bimap<i32, string>({ { 1, "alpha" }, { 2, "beta" }, { 3, "gamma" } }));
  testRoundtrip(make_bimap<string, i32>({ { "alpha", 1 }, { "beta", 2 } }));

  testRoundtrip(unordered_bimap<i32, i32> {});
  testRoundtrip(make_unordered_bimap<string, i32>({ { "alpha", 1 }, { "beta", 2 } }));
}

TEST(MODULE, Duration) {
  using namespace std::chrono;

  testRoundtrip(1ns);
  testRoundtrip(2us);
  testRoundtrip(3ms);
  testRoundtrip(4s);
  testRoundtrip(5min);
  testRoundtrip(-6h);
  testRoundtrip(days(7));
  testRoundtrip(weeks(8));
  testRoundtrip(months(9));
  testRoundtrip(years(10));
}

TEST(MODULE, Date) {
  using namespace std::chrono;

  testRoundtrip(year_month_day { 1970y, January, 1d });
  testRoundtrip(year_month_day { 1970y, January, 2d });
  testRoundtrip(year_month_day { -100y, January, 2d });
  testRoundtrip(year_month_day { 2026y, October, 23d });
}

TEST(MODULE, HourMinuteSecond) {
  using namespace std::chrono;

  testHourMinuteSecond(hh_mm_ss { 1h + 2min + 3s });
  testHourMinuteSecond(hh_mm_ss { -(111h + 2min + 3s + 123456us) });
  testHourMinuteSecond(hh_mm_ss<milliseconds> { 1h + 2min + 3s + 123ms });
  testHourMinuteSecond(hh_mm_ss<nanoseconds> { -(111h + 2min + 3s + 123456789ns) });
}

TEST(MODULE, TimeZone) {
  using namespace std::chrono;

  testTimeZone(rocket::chrono::locate_zone("Europe/Berlin"));
  testTimeZone(rocket::chrono::locate_zone("UTC"));
  testTimeZone(rocket::chrono::locate_zone("Etc/UTC"));
}

TEST(MODULE, Time) {
  using namespace std::chrono;

  testRoundtrip(sys_seconds { 0s });
  testRoundtrip(sys_seconds { -1000s });
  testRoundtrip(time_point_cast<nanoseconds>(rocket::chrono::now<system_clock>()));
}

TEST(MODULE, ZonedTime) {
  using namespace std::chrono;

  const auto now = time_point_cast<seconds>(rocket::chrono::now<system_clock>());
  testZonedTime(rocket::chrono::zoned_time(rocket::chrono::locate_zone("UTC"), now));
  testZonedTime(rocket::chrono::zoned_time(rocket::chrono::locate_zone("Europe/Berlin"), now));
  testZonedTime(rocket::chrono::zoned_time<nanoseconds>(
    rocket::chrono::current_zone(), rocket::chrono::now<system_clock>()));
}

TEST(MODULE, Interval) {
  using namespace rocket::math;

  testRoundtrip(ClosedInterval<f64>(-4.2_f64, 4.2_f64));
  testRoundtrip(OpenInterval<f64>());
  testRoundtrip(OpenInterval<i64>(nullopt, nullopt));
  testRoundtrip(RightOpenInterval<f64>(-4.2_f64, nullopt));
  testRoundtrip(LeftOpenInterval<i32>(1, 10));
}

TEST(MODULE, Declared) {
  testRoundtrip(MyStruct { 42, true, "hello", { 1, 2, 3 } });
  testRoundtrip(MyStruct {});
}

TEST(MODULE, Instance) {
  using type = reflect::Instance<MyStruct, MyStruct::Three>;
  testRoundtrip(type(MyStruct { 42, true, "hello", { 1, 2, 3 } }));
}

TEST(MODULE, VarRef) {
  testVarRefs();
}

TEST(MODULE, CodePoint) {
  using type = unicode::CodePoint;
  testRoundtrip(type('a'));
  testRoundtrip(type(U'€'));
  testRoundtrip(type(U'\U0010FFFF'));
}

TEST(MODULE, Character) {
  testCharacter(unicode::Character<char>("hello"s));
  testCharacter(unicode::Character<char32>(U"€"s));
  testCharacter(unicode::CharacterView<char>("hello"sv));
}

TEST(MODULE, CodePointInvalid) {
  // An array holding a valid code point at offset 1 and an invalid one at offset 6
  const vector<u8> tooLarge { 0x82, 0x1A, 0x00, 0x00, 0x00, 0x41, 0x1A, 0x00, 0x11, 0x00, 0x00 };
  const auto result1 = decode<vector<unicode::CodePoint>>(tooLarge);
  EXPECT_EQ(result1.error().message, "invalid code-point value 0x110000");
  EXPECT_EQ(result1.error().position, 6U);

  // The same with a surrogate
  const vector<u8> surrogate { 0x82, 0x1A, 0x00, 0x00, 0x00, 0x41, 0x1A, 0x00, 0x00, 0xD8, 0x00 };
  const auto result2 = decode<vector<unicode::CodePoint>>(surrogate);
  EXPECT_EQ(result2.error().message, "invalid code-point value 0xD800");
  EXPECT_EQ(result2.error().position, 6U);
}

TEST(MODULE, CharacterEmpty) {
  // An empty text string
  const vector<u8> empty { 0x60 };

  const auto character = decode<unicode::Character<char>>(empty);
  EXPECT_EQ(character.error().message, "expected a character");
  EXPECT_EQ(character.error().position, 0U);

  const auto view = decode<unicode::CharacterView<char>>(empty);
  EXPECT_EQ(view.error().message, "expected a character");
  EXPECT_EQ(view.error().position, 0U);

  // An array holding the text string "a" and an empty text string
  const vector<u8> array { 0x82, 0x61, 'a', 0x60 };

  const auto list = decode<vector<unicode::Character<char>>>(array);
  EXPECT_EQ(list.error().message, "expected a character");
  EXPECT_EQ(list.error().position, 3U);
}

// EOF
