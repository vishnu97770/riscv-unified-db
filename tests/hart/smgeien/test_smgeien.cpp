// Copyright (c) V Vishnu
// SPDX-License-Identifier: BSD-3-Clause-Clear

// Behavior of Smgeien in the generated harts. Quotations are from
// modules/ROOT/pages/smsdia.adoc in riscv/riscv-smmtt at the v0.9 tag.
//
// The harts model one supervisor interrupt domain, the current one. They have no
// msdcfg.SIDN, so these tests do not change domain.

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <memory>
#include <string>

#include "udb/config_validator.hpp"
#include "udb/hart_factory.hxx"
#include "udb/iss_soc_model.hpp"

using namespace udb;

namespace {

  using Soc = IssSocModel;
  constexpr uint64_t kAll = ~uint64_t{0};
  constexpr uint64_t kA = 1, kSgei = uint64_t{1} << 12, kVsei = uint64_t{1} << 10;
  constexpr uint64_t bit(unsigned n) { return uint64_t{1} << n; }
  // Bits count:1, one for each guest interrupt file.
  constexpr uint64_t files(unsigned count) { return count == 63 ? ~kA : bit(count + 1) - 2; }

  template <template <typename> class HartType, unsigned Xlen, unsigned Mgeilen, unsigned Geilen>
  struct Target {
    using Hart = HartType<Soc>;
    static constexpr unsigned xlen = Xlen, geilen = Geilen;
    static constexpr bool smgeien = true;
    static constexpr uint64_t writable = files(Mgeilen), implemented = files(Geilen);
    static std::string name() { return fmt::format("rv{}-m{}", Xlen, Mgeilen); }
  };

  using Rv32M1 = Target<Rv32M1_Hart, 32, 1, 1>;
  using Rv32M31 = Target<Rv32M31_Hart, 32, 31, 5>;
  using Rv64M0 = Target<Rv64M0_Hart, 64, 0, 0>;
  using Rv64M31 = Target<Rv64M31_Hart, 64, 31, 0>;
  using Rv64M63 = Target<Rv64M63_Hart, 64, 63, 63>;

  // H without Smgeien, so without mgeien.
  struct Rv32H5 {
    using Hart = Rv32H5_Hart<Soc>;
    static constexpr unsigned xlen = 32;
    static constexpr bool smgeien = false;
    static constexpr uint64_t implemented = files(5);
    static std::string name() { return "rv32-h5"; }
  };

  template <typename T>
  class Machine {
   public:
    Machine()
        : m_soc(4096, 0x80000000),
          m_hart(static_cast<typename T::Hart*>(HartFactory::create<Soc>(
              T::name(), 0,
              std::filesystem::path(__FILE__).parent_path() /
                  "../../../gen/cpp-hart/smgeien/configurations" / (T::name() + ".yaml"),
              m_soc))) {
      // Not Hart::reset(): with H, resetting hgatp reads a parameter that exists only for the
      // other XLEN, and aborts.
      for (const char* csr : {"hgeip", "hgeie", "hvip", "hip"}) m_hart->csr(csr)->reset();
      set_pending(0);
      if (T::smgeien) {
        m_hart->csr("mgeien")->reset();
        write("mgeien", 0);
      }
    }

    // As a CSR instruction reads it: the hart returns all 64 bits, and the instruction keeps XLEN.
    uint64_t read(const std::string& csr) {
      const uint64_t value = m_hart->csr(csr)->sw_read(Bits<8>{T::xlen}).get();
      return T::xlen == 32 ? value & 0xffffffff : value;
    }
    // Whether these bits of a CSR are defined, and zero. A value that is undefined throws.
    bool are_zero(const std::string& csr, uint64_t bits) {
      try {
        return (m_hart->csr(csr)->sw_read(Bits<8>{T::xlen}) & Bits<64>{bits}).get() == 0;
      } catch (const std::exception&) {
        return false;
      }
    }
    void write(const std::string& csr, uint64_t value) {
      REQUIRE(m_hart->csr(csr)->sw_write(Bits<64>{value}, Bits<8>{T::xlen}));
    }
    // The guest interrupt files are outside the hart; this is their input to it.
    void set_pending(uint64_t pending) {
      m_hart->_csrContainer().hgeip.GEI_PENDING()._hw_write(Bits<T::xlen - 1>{pending >> 1});
    }
    // hstatus.VGEIN. A write of the whole register needs fields that have no defined value yet.
    void select_file(unsigned file) {
      m_hart->_csrContainer().hstatus.VGEIN()._hw_write(Bits<6>{file});
    }

   private:
    Soc m_soc;
    std::unique_ptr<typename T::Hart> m_hart;
  };

}  // namespace

#define SMGEIEN_TEST(name) \
  TEMPLATE_TEST_CASE(name, "[smgeien]", Rv32M1, Rv32M31, Rv64M0, Rv64M31, Rv64M63)

// "bits `MGEILEN:1` shall be writable in `mgeien`. All other bit positions in the `GIF` field
// shall be read-only zeros."
SMGEIEN_TEST("mgeien holds A and bits MGEILEN:1, and no other") {
  Machine<TestType> m;
  m.write("mgeien", kAll);
  CHECK(m.read("mgeien") == (TestType::writable | kA));
  m.write("mgeien", kA);
  CHECK(m.read("mgeien") == kA);
  m.write("mgeien", kAll & ~kA);
  CHECK(m.read("mgeien") == TestType::writable);
  m.write("mgeien", 0);
  CHECK(m.read("mgeien") == 0);
  for (unsigned i = 1; i < TestType::xlen; ++i) {
    CAPTURE(i);
    m.write("mgeien", bit(i));
    CHECK(m.read("mgeien") == (bit(i) & TestType::writable));
  }
}

// "Bits `GEILEN:1` of `hgeip` are read-only aliases of the same bits in the internal `hgeip`
// register [...] if the bit at the same position in `mgeien` is 1. All other bits of `hgeip`
// are zero."
SMGEIEN_TEST("hgeip shows only the files that mgeien gives access to") {
  Machine<TestType> m;
  m.set_pending(TestType::implemented);
  CHECK(m.read("hgeip") == 0);
  m.write("mgeien", kA);
  CHECK(m.read("hgeip") == 0);
  m.write("mgeien", kAll);
  CHECK(m.read("hgeip") == TestType::implemented);
  for (unsigned file = 1; file <= TestType::geilen; ++file) {
    CAPTURE(file);
    m.write("mgeien", bit(file));
    CHECK(m.read("hgeip") == bit(file));
  }
}

// "Bits `GEILEN:1` of `hgeie` are writable aliases of the same bits in the internal `hgeie`
// register [...] if the bit at the same position in `mgeien` is 1. All other bits of `hgeie`
// are read-only zero."
SMGEIEN_TEST("hgeie reads and writes only the files that mgeien gives access to") {
  Machine<TestType> m;
  m.write("mgeien", kAll);
  m.write("hgeie", kAll);
  CHECK(m.read("hgeie") == TestType::implemented);

  for (unsigned file = 1; file <= TestType::geilen; ++file) {
    CAPTURE(file);
    m.write("mgeien", kAll);
    m.write("hgeie", kAll);
    m.write("mgeien", bit(file));
    CHECK(m.read("hgeie") == bit(file));
    m.write("hgeie", 0);
    CHECK(m.read("hgeie") == 0);
    // The enables that the write could not reach are still set.
    m.write("mgeien", kAll);
    CHECK(m.read("hgeie") == (TestType::implemented & ~bit(file)));
  }

  m.write("mgeien", kAll);
  m.write("hgeie", 0);
  m.write("mgeien", 0);
  m.write("hgeie", kAll);
  CHECK(m.read("hgeie") == 0);
  m.write("mgeien", kAll);
  CHECK(m.read("hgeie") == 0);
}

// Hypervisor extension: SGEIP "is 1 if and only if the bitwise logical-AND of CSRs hgeip and
// hgeie is nonzero in any bit", and those CSRs show only the accessible files.
SMGEIEN_TEST("a file that mgeien hides does not make SGEIP pending") {
  Machine<TestType> m;
  // hip also reads hvip and hstatus.VGEIN, which have no defined value until software writes them.
  m.write("hvip", 0);
  m.select_file(0);
  m.write("mgeien", kAll);
  m.write("hgeie", kAll);
  CHECK((m.read("hip") & kSgei) == 0);
  for (unsigned file = 1; file <= TestType::geilen; ++file) {
    CAPTURE(file);
    m.set_pending(bit(file));
    m.write("mgeien", kAll);
    CHECK((m.read("hip") & kSgei) != 0);
    m.write("mgeien", kAll & ~bit(file));
    CHECK((m.read("hip") & kSgei) == 0);
  }
}

// Hypervisor extension: VSEIP in hip "is the logical-OR of [...] bit VSEIP of `hvip`; the bit of
// `hgeip` selected by `hstatus`.VGEIN; and any other platform-specific external interrupt signal
// directed to VS-level."
SMGEIEN_TEST("VSEIP includes the file that VGEIN selects, unless mgeien hides it") {
  Machine<TestType> m;
  m.write("hvip", 0);
  m.write("mgeien", kAll);
  m.write("hgeie", 0);  // VSEIP does not depend on it, but SGEIP does
  // VGEIN 0 selects no file.
  m.select_file(0);
  m.set_pending(TestType::implemented);
  CHECK((m.read("hip") & kVsei) == 0);
  for (unsigned file = 1; file <= TestType::geilen; ++file) {
    CAPTURE(file);
    m.select_file(file);
    m.write("mgeien", kAll);
    m.set_pending(bit(file));
    CHECK((m.read("hip") & kVsei) != 0);
    // The other files do not matter.
    m.set_pending(TestType::implemented & ~bit(file));
    CHECK((m.read("hip") & kVsei) == 0);
    m.set_pending(bit(file));
    m.write("mgeien", kAll & ~bit(file));
    CHECK((m.read("hip") & kVsei) == 0);
    // hvip.VSEIP does not depend on the file.
    m.write("hvip", kVsei);
    CHECK((m.read("hip") & kVsei) != 0);
    m.write("hvip", 0);
  }
}

// "All other bits of `hgeip` are zero." and "All other bits of `hgeie` are read-only zero."
// Here mgeien opens every file it can, and MGEILEN may be larger than GEILEN.
SMGEIEN_TEST("guest interrupt files above GEILEN are not visible") {
  Machine<TestType> m;
  m.write("hvip", 0);
  m.write("mgeien", kAll);
  // Before software writes hgeie, only the enables of implemented files are undefined.
  CHECK(m.are_zero("hgeie", ~TestType::implemented));
  m.write("hgeie", kAll);
  m.set_pending(kAll);
  CHECK(m.read("hgeip") == TestType::implemented);
  CHECK(m.read("hgeie") == TestType::implemented);
  m.set_pending(~TestType::implemented);
  CHECK(m.read("hgeip") == 0);
  CHECK((m.read("hip") & kSgei) == 0);
}

// Any order of changes to mgeien, hgeie and the pending interrupts, against a model of the
// internal registers.
SMGEIEN_TEST("hidden enables survive every change of mgeien") {
  Machine<TestType> m;
  m.write("mgeien", kAll);
  m.write("hgeie", 0);
  uint64_t internal_hgeie = 0, random = 0x9e3779b97f4a7c15;
  const auto next = [&random] {
    random ^= random << 13;
    random ^= random >> 7;
    random ^= random << 17;
    return random;
  };
  for (int i = 0; i < 1000; ++i) {
    CAPTURE(i);
    const uint64_t mgeien = next(), hgeie = next(), pending = next();
    const uint64_t visible = mgeien & TestType::implemented;
    m.write("mgeien", mgeien);
    m.set_pending(pending);
    m.write("hgeie", hgeie);
    internal_hgeie = (internal_hgeie & ~visible) | (hgeie & visible);
    REQUIRE(m.read("hgeie") == (internal_hgeie & visible));
    REQUIRE(m.read("hgeip") == (pending & visible));
    m.write("mgeien", kAll);
    REQUIRE(m.read("hgeie") == internal_hgeie);
  }
}

// Hypervisor extension: "bits GEILEN:1 shall be writable in `hgeie`, and all other bit positions
// shall be read-only zeros in both `hgeip` and `hgeie`."
TEST_CASE("without Smgeien, files above GEILEN are not visible either", "[smgeien]") {
  Machine<Rv32H5> m;
  CHECK(m.are_zero("hgeie", ~Rv32H5::implemented));
  m.write("hgeie", kAll);
  m.set_pending(kAll);
  CHECK(m.read("hgeip") == Rv32H5::implemented);
  CHECK(m.read("hgeie") == Rv32H5::implemented);
}
