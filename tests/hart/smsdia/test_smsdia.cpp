// Copyright (c) V Vishnu
// SPDX-License-Identifier: BSD-3-Clause-Clear

// Behavior of Smsdia in the generated harts. Quotations are from
// modules/ROOT/pages/smsdia.adoc in riscv/riscv-smmtt at the v0.9 tag, or from smsd.adoc
// there where that is said.

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>

#include "udb/config_validator.hpp"
#include "udb/hart_factory.hxx"
#include "udb/iss_soc_model.hpp"

using namespace udb;

namespace {

  using Soc = IssSocModel;
  constexpr uint64_t kAll = ~uint64_t{0};
  constexpr unsigned kMsi = 3, kMti = 7, kSei = 9, kMei = 11, kMsdei = 14;
  constexpr uint64_t bit(unsigned n) { return uint64_t{1} << n; }
  constexpr uint64_t kProgram = 0x80000000, kHandler = 0x80000100, kUser = 0x80000200;
  constexpr uint32_t kNop = 0x13, kMret = 0x30200073;
  constexpr uint32_t kCsrsMieX6 = 0x304 << 20 | 6 << 15 | 2 << 12 | 0x73;

  template <template <typename> class HartType, unsigned Xlen, unsigned Domains>
  struct Target {
    using Hart = HartType<Soc>;
    static constexpr unsigned xlen = Xlen, domains = Domains;
    static constexpr uint64_t implemented = Domains == 64 ? kAll : bit(Domains % 64) - 1;
    static std::string name() {
      return Domains == 0 ? fmt::format("rv{}-smsd", Xlen) : fmt::format("rv{}-d{}", Xlen, Domains);
    }
  };

  using Rv32D33 = Target<Rv32D33_Hart, 32, 33>;
  using Rv32D64 = Target<Rv32D64_Hart, 32, 64>;
  using Rv64D1 = Target<Rv64D1_Hart, 64, 1>;
  using Rv64D64 = Target<Rv64D64_Hart, 64, 64>;
  using Rv64Smsd = Target<Rv64Smsd_Hart, 64, 0>;  // without Smsdia

  template <typename T>
  class Machine {
   public:
    Machine()
        : m_soc(4096, 0x80000000),
          m_hart(static_cast<typename T::Hart*>(HartFactory::create<Soc>(
              T::name(), 0,
              std::filesystem::path(__FILE__).parent_path() /
                  "../../../gen/cpp-hart/smsdia/configurations" / (T::name() + ".yaml"),
              m_soc))) {
      m_hart->reset(0x80000000);
    }

    // As a CSR instruction reads it: the hart returns all 64 bits, and the instruction keeps XLEN.
    uint64_t read(const std::string& csr) {
      const uint64_t value = m_hart->csr(csr)->sw_read(Bits<8>{T::xlen}).get();
      return T::xlen == 32 ? value & 0xffffffff : value;
    }
    void write(const std::string& csr, uint64_t value) {
      REQUIRE(m_hart->csr(csr)->sw_write(Bits<64>{value}, Bits<8>{T::xlen}));
    }
    bool msdei(const std::string& csr) { return read(csr) & bit(kMsdei); }

    uint64_t enabled_domains() {
      return T::xlen == 32 ? read("msideieh") << 32 | read("msideie") : read("msideie");
    }
    void enable_domains(uint64_t domains) {
      if (T::xlen == 32) {
        write("msideie", domains & 0xffffffff);
        write("msideieh", domains >> 32);
      } else {
        write("msideie", domains);
      }
    }
    // The interrupt controllers are outside the hart; this is their input to it.
    void set_pending_domains(uint64_t domains) {
      m_hart->_csrContainer().msideip.PENDING()._hw_write(Bits<64>{domains});
    }

    // The hart looks for interrupts again only when the mode changes or an interrupt signal does.
    // It does not do so after a CSR write, so ask for it.
    auto taken_in(PrivilegeMode mode) {
      m_hart->set_mode_no_refresh(mode);
      m_hart->refresh_pending_interrupts();
      if (m_hart->pending_and_enabled_interrupts.get() == 0) return std::string{"nothing"};
      const auto [code, destination] = m_hart->choose_interrupt();
      return fmt::format("{} in {}", static_cast<unsigned>(code.value()),
                         destination == PrivilegeMode{PrivilegeMode::M} ? "M" : "S");
    }

    // Fetches and executes one instruction at `pc`, or takes an interrupt and executes the first
    // instruction of its handler. Nothing here asks the hart to look for interrupts.
    void run(uint64_t pc, uint32_t instruction, uint64_t x6 = 0) {
      m_soc.write_physical_memory_32(kHandler, kNop);
      m_soc.write_physical_memory_32(pc, instruction);
      m_hart->set_pc(pc);
      m_hart->set_xreg(6, x6);
      m_hart->run_one();
    }
    void run_next() { m_hart->run_one(); }
    // Enables MSDEI for M-mode, and executes an mret to U-mode.
    void return_to_user() {
      write("mideleg", 0);
      write("mie", bit(kMsdei));
      write("mtvec", kHandler);
      write("mepc", kUser);
      write("mstatus", 0);  // MPP is U
      m_soc.write_physical_memory_32(kUser, kNop);
      run(kProgram, kMret);
    }

    typename T::Hart& hart() { return *m_hart; }

   private:
    Soc m_soc;
    std::unique_ptr<typename T::Hart> m_hart;
  };

}  // namespace

#define SMSDIA_TEST(name) TEMPLATE_TEST_CASE(name, "[smsdia]", Rv32D33, Rv32D64, Rv64D1, Rv64D64)

// UDB's hart rejects any use of an undefined value, so this fails if MSDEIP needs msideie.
SMSDIA_TEST("MSDEI is not pending after reset, before software writes msideie") {
  Machine<TestType> m;
  CHECK_FALSE(m.msdei("mip"));
}

SMSDIA_TEST("msideie holds an enable for each implemented domain and no other") {
  Machine<TestType> m;
  m.enable_domains(kAll);
  CHECK(m.enabled_domains() == TestType::implemented);
  m.enable_domains(0);
  CHECK(m.enabled_domains() == 0);
}

// "`msideieh` is a 32-bit read-write machine-mode register which aliases bits 63:32"
TEMPLATE_TEST_CASE("on RV32 each half of msideie is written alone", "[smsdia]", Rv32D33, Rv32D64) {
  Machine<TestType> m;
  m.enable_domains(kAll);
  m.write("msideie", 0);
  CHECK(m.enabled_domains() == (TestType::implemented & ~uint64_t{0xffffffff}));
  m.enable_domains(kAll);
  m.write("msideieh", 0);
  CHECK(m.enabled_domains() == 0xffffffff);
  m.set_pending_domains(TestType::implemented);
  CHECK(m.read("msideip") == 0xffffffff);
  CHECK(m.read("msideiph") == TestType::implemented >> 32);
}

// "`mip.MSDEIP` [...] is set to 1 if the bitwise logical AND of CSRs `msideip` and
// `msideie` is nonzero in any bit."
SMSDIA_TEST("MSDEIP is set only by a domain that is both pending and enabled") {
  Machine<TestType> m;
  for (unsigned domain : {0u, 1u, 31u, 32u, 63u}) {
    if (domain >= TestType::domains) continue;
    CAPTURE(domain);
    m.enable_domains(bit(domain));
    m.set_pending_domains(bit(domain));
    CHECK(m.msdei("mip"));
    m.set_pending_domains(TestType::implemented & ~bit(domain));
    CHECK_FALSE(m.msdei("mip"));
    m.set_pending_domains(0);
    CHECK_FALSE(m.msdei("mip"));
    m.set_pending_domains(bit(domain));
    m.enable_domains(0);
    CHECK_FALSE(m.msdei("mip"));
  }
}

// "The `mip.MSDEIP` bit read-only"
SMSDIA_TEST("software cannot change MSDEIP by writing mip") {
  Machine<TestType> m;
  m.enable_domains(1);
  m.set_pending_domains(1);
  m.write("mip", 0);
  CHECK(m.msdei("mip"));
  m.set_pending_domains(0);
  m.write("mip", bit(kMsdei));
  CHECK_FALSE(m.msdei("mip"));
}

// "When bit 14 of `mideleg` is zero, `sip.MSDEIP` and `sie.MSDEIE` are read-only zeros.
// Else, [they] are aliases of `mip.MSDEIP` and `mie.MSDEIE`."
SMSDIA_TEST("S-mode sees MSDEI only when it is delegated") {
  Machine<TestType> m;
  m.enable_domains(1);
  m.set_pending_domains(1);
  m.write("mie", bit(kMsdei));

  m.write("mideleg", 0);
  CHECK_FALSE(m.msdei("sip"));
  CHECK_FALSE(m.msdei("sie"));
  m.write("sie", 0);
  CHECK(m.msdei("mie"));

  m.write("mideleg", bit(kMsdei));
  CHECK(m.msdei("sip"));
  CHECK(m.msdei("sie"));
  m.write("sie", 0);
  CHECK_FALSE(m.msdei("mie"));
  m.write("sie", bit(kMsdei));
  CHECK(m.msdei("mie"));
  m.set_pending_domains(0);
  CHECK_FALSE(m.msdei("sip"));
}

// Not specific to Smsdia: sip.SEIP is a view of mip.SEIP, which includes the signal from
// the interrupt controller.
SMSDIA_TEST("sip shows the supervisor external interrupt signal") {
  Machine<TestType> m;
  m.write("mideleg", bit(kSei));
  m.hart().set_smode_ext_int();
  CHECK((m.read("mip") & bit(kSei)) != 0);
  CHECK((m.read("sip") & bit(kSei)) != 0);
  m.hart().clear_smode_ext_int();
  CHECK((m.read("sip") & bit(kSei)) == 0);
}

// "MEI, MSI, MTI, MSDEI, SEI, SSI, STI, SGEI, VSEI, VSSI, VSTI, LCOFI"
SMSDIA_TEST("MSDEI has priority below MTI and above SEI") {
  Machine<TestType> m;
  const auto highest = [&](uint64_t mask) {
    return m.hart().highest_priority_interrupt(Bits<TestType::xlen>{mask}).value();
  };
  for (unsigned higher : {kMei, kMsi, kMti}) CHECK(highest(bit(higher) | bit(kMsdei)) == higher);
  for (unsigned lower : {9u, 5u, 1u}) CHECK(highest(bit(lower) | bit(kMsdei)) == kMsdei);
  CHECK(highest(bit(kMsdei)) == kMsdei);
}

SMSDIA_TEST("MSDEI is taken in the mode that mideleg selects") {
  Machine<TestType> m;
  const PrivilegeMode machine{PrivilegeMode::M}, supervisor{PrivilegeMode::S};
  constexpr uint64_t kSie = bit(1), kMie = bit(3);
  m.enable_domains(1);
  m.set_pending_domains(1);
  m.write("mie", bit(kMsdei) | bit(kSei));
  m.write("mstatus", kMie | kSie);

  m.write("mideleg", 0);
  CHECK(m.taken_in(machine) == "14 in M");
  CHECK(m.taken_in(supervisor) == "14 in M");

  m.write("mideleg", bit(kMsdei));
  CHECK(m.taken_in(machine) == "nothing");
  CHECK(m.taken_in(supervisor) == "14 in S");

  // "Multiple simultaneous interrupts destined for different privilege modes are handled in
  // decreasing order of destined privilege mode."
  m.hart().set_smode_ext_int();
  CHECK(m.taken_in(supervisor) == "9 in M");
  m.write("mideleg", bit(kMsdei) | bit(kSei));
  CHECK(m.taken_in(supervisor) == "14 in S");

  m.write("mie", bit(kSei));
  CHECK(m.taken_in(supervisor) == "9 in S");
}

// The tests above ask the hart to look for interrupts. These run instructions instead.
SMSDIA_TEST("a program that returns to U-mode takes a pending MSDEI") {
  const bool enabled = GENERATE(true, false);
  CAPTURE(enabled);
  Machine<TestType> m;
  m.enable_domains(enabled ? 1 : 0);
  m.set_pending_domains(1);
  m.return_to_user();
  REQUIRE(m.hart().mode() == PrivilegeMode{PrivilegeMode::U});
  REQUIRE(m.hart().pc() == kUser);
  CHECK(m.hart().pending_and_enabled_interrupts.get() == (enabled ? bit(kMsdei) : 0));
  if (!enabled) return;
  m.run_next();
  CHECK(m.hart().mode() == PrivilegeMode{PrivilegeMode::M});
  CHECK(m.read("mcause") == (bit(TestType::xlen - 1) | kMsdei));
  CHECK(m.read("mepc") == kUser);
}

// The two tests below fail today, because of defects in UDB's hart that are not in Smsdia.
// tests/hart/README.md describes them. !shouldfail makes CI red when a defect is fixed, so that the
// tag can go. Only the last check of each may fail: if the program did not run as intended, the
// test passes, which the tag reports as an error.
#define KNOWN_DEFECT_TEST(name) \
  TEMPLATE_TEST_CASE(name, "[smsdia][!shouldfail]", Rv32D33, Rv32D64, Rv64D1, Rv64D64)

// mtvec.yaml: "When Direct, all synchronous exceptions and asynchronous interrupts jump to"
// mtvec.BASE. The hart runs the interrupted instruction instead, now in M-mode.
KNOWN_DEFECT_TEST("the hart runs the handler when it takes MSDEI") {
  Machine<TestType> m;
  m.enable_domains(1);
  m.set_pending_domains(1);
  m.return_to_user();
  m.run_next();
  if (m.read("mcause") != (bit(TestType::xlen - 1) | kMsdei) || m.read("mepc") != kUser) return;
  CHECK(m.hart().pc() == kHandler + 4);
}

// ISA manual, machine.adoc: the conditions for an interrupt "must also be evaluated immediately
// following the execution of an xRET instruction or an explicit write to a CSR on which these
// interrupt trap conditions expressly depend (including mip, mie, mstatus, and mideleg)."
KNOWN_DEFECT_TEST("the hart looks for interrupts after a write to mie") {
  Machine<TestType> m;
  m.enable_domains(1);
  m.set_pending_domains(1);
  m.write("mideleg", 0);
  m.write("mie", 0);
  m.write("mstatus", bit(3));  // MIE
  m.run(kProgram, kCsrsMieX6, bit(kMsdei));
  if (m.hart().pc() != kProgram + 4 || m.read("mie") != bit(kMsdei) || !m.msdei("mip")) return;
  CHECK(m.hart().pending_and_enabled_interrupts.get() == bit(kMsdei));
}

// "The `SIDN` field is a WLRL field where the only legal values are between 0 and the maximum
// implemented _supervisor interrupt domain number_, inclusive."
SMSDIA_TEST("SIDN holds the number of every implemented domain") {
  Machine<TestType> m;
  for (unsigned domain = 0; domain < TestType::domains; domain++) {
    m.write("msdcfg", domain);
    CHECK(m.read("msdcfg") == domain);
  }
}

// ISA manual, "Write/Read Only Legal Values (WLRL)": an illegal write may trap, and these harts
// have TRAP_ON_ILLEGAL_WLRL. sw_write returns false for the CSR instruction to raise the exception.
// With one domain SIDN is read-only zero instead, so nothing written to it is illegal.
SMSDIA_TEST("an illegal write of SIDN is rejected and selects no other domain") {
  Machine<TestType> m;
  for (unsigned number = TestType::domains; number < 64; number++) {
    m.write("msdcfg", TestType::domains - 1);
    CAPTURE(number);
    const bool written =
        m.hart().csr("msdcfg")->sw_write(Bits<64>{number}, Bits<8>{TestType::xlen});
    CHECK(written == (TestType::domains == 1));
    CHECK(m.read("msdcfg") == TestType::domains - 1);
  }
}

// smsd.adoc: "Implementations without a defined use for these bits shall return zero when read."
SMSDIA_TEST("the bits of msdcfg above SIDN are read-only zero") {
  Machine<TestType> m;
  m.write("msdcfg", (kAll << 6 | (TestType::domains - 1)) & (kAll >> (64 - TestType::xlen)));
  CHECK(m.read("msdcfg") == TestType::domains - 1);
}

// "If there is only a single _supervisor interrupt domain_ connected to the hart, then `SIDN`
// may be read-only zero." UDB makes it so, from reset on.
TEST_CASE("with one domain SIDN is read-only zero", "[smsdia]") {
  Machine<Rv64D1> m;
  CHECK(m.read("msdcfg") == 0);
  m.write("msdcfg", kAll);
  CHECK(m.read("msdcfg") == 0);
}

// smsd.adoc: "if no optional extensions are implemented, this CSR becomes read-only zero."
TEST_CASE("without Smsdia msdcfg is read-only zero", "[smsd]") {
  Machine<Rv64Smsd> m;
  CHECK(m.read("msdcfg") == 0);
  m.write("msdcfg", kAll);
  CHECK(m.read("msdcfg") == 0);
}
