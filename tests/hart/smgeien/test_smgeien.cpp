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
  constexpr uint64_t kA = 1, kSgei = uint64_t{1} << 12;
  constexpr uint64_t bit(unsigned n) { return uint64_t{1} << n; }
  // Bits count:1, one for each guest interrupt file.
  constexpr uint64_t files(unsigned count) { return count == 63 ? ~kA : bit(count + 1) - 2; }

  template <template <typename> class HartType, unsigned Xlen, unsigned Mgeilen, unsigned Geilen>
  struct Target {
    using Hart = HartType<Soc>;
    static constexpr unsigned xlen = Xlen, geilen = Geilen;
    static constexpr uint64_t writable = files(Mgeilen), implemented = files(Geilen);
    static std::string name() { return fmt::format("rv{}-m{}", Xlen, Mgeilen); }
  };

  using Rv32M1 = Target<Rv32M1_Hart, 32, 1, 1>;
  using Rv32M31 = Target<Rv32M31_Hart, 32, 31, 5>;
  using Rv64M0 = Target<Rv64M0_Hart, 64, 0, 0>;
  using Rv64M63 = Target<Rv64M63_Hart, 64, 63, 63>;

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
      for (const char* csr : {"mgeien", "hgeip", "hgeie", "hvip", "hip"}) m_hart->csr(csr)->reset();
      set_pending(0);
      write("mgeien", 0);
    }

    // As a CSR instruction reads it: the hart returns all 64 bits, and the instruction keeps XLEN.
    uint64_t read(const std::string& csr) {
      const uint64_t value = m_hart->csr(csr)->sw_read(Bits<8>{T::xlen}).get();
      return T::xlen == 32 ? value & 0xffffffff : value;
    }
    void write(const std::string& csr, uint64_t value) {
      REQUIRE(m_hart->csr(csr)->sw_write(Bits<64>{value}, Bits<8>{T::xlen}));
    }
    // The guest interrupt files are outside the hart; this is their input to it.
    void set_pending(uint64_t pending) {
      m_hart->_csrContainer().hgeip.GEI_PENDING()._hw_write(Bits<T::xlen - 1>{pending >> 1});
    }

   private:
    Soc m_soc;
    std::unique_ptr<typename T::Hart> m_hart;
  };

}  // namespace

#define SMGEIEN_TEST(name) TEMPLATE_TEST_CASE(name, "[smgeien]", Rv32M1, Rv32M31, Rv64M0, Rv64M63)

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
  // hip also reads hvip, which has no defined value until software writes it.
  m.write("hvip", 0);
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
