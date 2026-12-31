// Copyright (c) V Vishnu
// SPDX-License-Identifier: BSD-3-Clause-Clear

// Behavior of Smijt in the generated harts. Quotations are from src/aclic.adoc in
// riscv/riscv-fast-interrupt at the v0.21 tag, section "Support for interrupt jump table (Smijt,
// Ssijt)".

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include "udb/config_validator.hpp"
#include "udb/hart_factory.hxx"
#include "udb/iss_soc_model.hpp"

using namespace udb;

namespace {

  using Soc = IssSocModel;
  constexpr uint64_t kMemory = 0x80000000, kProgram = kMemory, kTrap = kMemory + 0x100;
  constexpr uint64_t kHandler = kMemory + 0x200, kTable = kMemory + 0x1000;
  constexpr uint32_t kNop = 0x13, kEcall = 0x73;
  constexpr uint32_t kMijt = 0x307;
  constexpr uint64_t kIllegalInstruction = 2, kEcallFromM = 11, kMti = 7;
  constexpr uint64_t kDirect = 0, kVectored = 1, kReserved = 2, kJumpTable = 3;
  constexpr uint64_t bit(unsigned n) { return uint64_t{1} << n; }

  // `shamts` has bit n set when SHAMT can be n.
  template <template <typename> class HartType, unsigned Xlen, uint64_t Alignment, unsigned Shamts>
  struct Target {
    using Hart = HartType<Soc>;
    static constexpr unsigned xlen = Xlen, shamts = Shamts;
    static constexpr uint64_t alignment = Alignment;
    static constexpr uint64_t ones = ~uint64_t{0} >> (64 - Xlen);
    static std::string name() {
      if (Alignment == 0) return "rv64-none";
      return Shamts == bit(2) ? "rv64-s2" : fmt::format("rv{}-a{}", Xlen, Alignment);
    }
  };

  using Rv32A64 = Target<Rv32A64_Hart, 32, 64, 0b1111>;
  using Rv64A4096 = Target<Rv64A4096_Hart, 64, 4096, 0b1001>;
  using Rv64S2 = Target<Rv64S2_Hart, 64, 64, 0b0100>;
  using Rv64None = Target<Rv64None_Hart, 64, 0, 0>;  // without Smijt

  template <typename T>
  class Machine {
   public:
    Machine()
        : m_soc(8192, kMemory),
          m_hart(static_cast<typename T::Hart*>(HartFactory::create<Soc>(
              T::name(), 0,
              std::filesystem::path(__FILE__).parent_path() /
                  "../../../gen/cpp-hart/smijt/configurations" / (T::name() + ".yaml"),
              m_soc))) {
      m_hart->reset(kProgram);
    }

    // As a CSR instruction reads it: the hart returns all 64 bits, and the instruction keeps XLEN.
    uint64_t read(const std::string& csr) {
      return m_hart->csr(csr)->sw_read(Bits<8>{T::xlen}).get() & T::ones;
    }
    // Nothing when the value is not defined, which UDB's hart reports by an exception.
    std::optional<uint64_t> read_if_defined(const std::string& csr) {
      try {
        return read(csr);
      } catch (const std::exception&) {
        return std::nullopt;
      }
    }
    void write(const std::string& csr, uint64_t value) {
      REQUIRE(m_hart->csr(csr)->sw_write(Bits<64>{value}, Bits<8>{T::xlen}));
    }

    void store(uint64_t address, uint32_t word) { m_soc.write_physical_memory_32(address, word); }
    // Fetches and executes one instruction.
    void run(uint32_t instruction, uint64_t x6 = 0) {
      store(kProgram, instruction);
      m_hart->set_pc(kProgram);
      m_hart->set_xreg(5, 0);
      m_hart->set_xreg(6, x6);
      m_hart->run_one();
    }
    uint64_t x5() { return m_hart->xreg(5) & T::ones; }
    uint64_t pc() { return m_hart->pc() & T::ones; }
    typename T::Hart& hart() { return *m_hart; }

   private:
    Soc m_soc;
    std::unique_ptr<typename T::Hart> m_hart;
  };

  // csrrw x5, csr, x6
  constexpr uint32_t csrrw(uint32_t csr) { return csr << 20 | 6 << 15 | 1 << 12 | 5 << 7 | 0x73; }
  template <typename T>
  constexpr uint64_t legal_shamt() {
    return static_cast<uint64_t>(__builtin_ctz(T::shamts));
  }

}  // namespace

#define SMIJT_TEST(name) TEMPLATE_TEST_CASE(name, "[smijt]", Rv32A64, Rv64A4096, Rv64S2)

// "The address held in xijt is aligned on a 64-byte or greater power-of-two boundary." and
// "The actual alignment can be determined by writing ones to the low-order bits then reading
// them back."
SMIJT_TEST("mijt.BASE keeps the address bits from the alignment up, and no other") {
  Machine<TestType> m;
  const uint64_t shamt = legal_shamt<TestType>();
  const uint64_t base = TestType::ones & ~(TestType::alignment - 1);
  m.write("mijt", (TestType::ones & ~uint64_t{3}) | shamt);
  CHECK(m.read("mijt") == (base | shamt));
  m.write("mijt", shamt);
  CHECK(m.read("mijt") == shamt);
  // One bit at a time. Bits 5:2 are reserved, and UDB makes them read-only zero.
  for (unsigned i = 2; i < TestType::xlen; ++i) {
    CAPTURE(i);
    m.write("mijt", bit(i) | shamt);
    CHECK(m.read("mijt") == ((bit(i) & base) | shamt));
  }
}

// SHAMT is WARL, and MIJT_SHAMT_LEGAL_VALUES has its legal values.
SMIJT_TEST("mijt.SHAMT holds each legal value, and never an illegal one") {
  Machine<TestType> m;
  const bool read_only = __builtin_popcount(TestType::shamts) == 1;
  for (unsigned shamt = 0; shamt < 4; ++shamt) {
    CAPTURE(shamt);
    m.write("mijt", kTable | shamt);
    const auto value = m.read_if_defined("mijt");
    if (TestType::shamts & bit(shamt)) {
      CHECK(value == (kTable | shamt));
    } else if (read_only) {
      CHECK(value == (kTable | legal_shamt<TestType>()));
    } else {
      // The specification lets an implementation choose any legal value, so UDB leaves it open.
      CHECK_FALSE(value.has_value());
    }
  }
  // A legal write afterwards is not affected.
  m.write("mijt", kTable | legal_shamt<TestType>());
  CHECK(m.read("mijt") == (kTable | legal_shamt<TestType>()));
}

SMIJT_TEST("a CSR instruction reads and writes mijt") {
  Machine<TestType> m;
  const uint64_t shamt = legal_shamt<TestType>();
  m.write("mijt", kTable | shamt);
  m.run(csrrw(kMijt), 0x40000000 | 0x3c | shamt);
  CHECK(m.pc() == kProgram + 4);
  CHECK(m.x5() == (kTable | shamt));
  CHECK(m.read("mijt") == (0x40000000 | shamt));
}

// "Interrupt jump table mode is encoded as a new state in the existing xtvec WARL register, where
// xtvec.mode (the two least-significant bits) is `11`."
SMIJT_TEST("mtvec takes mode 3, with a BASE that only has to be 4-byte aligned") {
  Machine<TestType> m;
  m.write("mijt", kTable | legal_shamt<TestType>());
  m.write("mtvec", (kTrap + 4) | kJumpTable);
  CHECK(m.read("mtvec") == ((kTrap + 4) | kJumpTable));
  // Mode 2 is not defined, so the write is illegal, and this configuration keeps the old value.
  m.write("mtvec", kMemory | kReserved);
  CHECK(m.read("mtvec") == ((kTrap + 4) | kJumpTable));
  // The other modes can still be selected, and neither CSR changes the other.
  for (uint64_t mode : {kDirect, kVectored, kJumpTable}) {
    m.write("mtvec", kMemory | mode);
    CHECK(m.read("mtvec") == (kMemory | mode));
  }
  CHECK(m.read("mijt") == (kTable | legal_shamt<TestType>()));
}

// The table in the specification is "PC on Interrupt". Exceptions still go to mtvec.BASE.
SMIJT_TEST("an exception in mode 3 goes to mtvec.BASE") {
  Machine<TestType> m;
  m.write("mijt", kTable | legal_shamt<TestType>());
  m.write("mtvec", kTrap | kJumpTable);
  m.run(kEcall);
  CHECK(m.pc() == kTrap);
  CHECK(m.read("mcause") == kEcallFromM);
  CHECK(m.read("mepc") == kProgram);
}

// "entry = M[JTBASE + (vtoffset << (xijt.SHAMT + log2(XLEN/8)))]", where vtoffset is minus the
// major interrupt identity for an interrupt that is not external. "If the read is successful and
// the LSB of entry is one, the hart clears the low bit(s) [...] and sets the PC to this handler
// address."
// UDB's hart does not read the table, and it also loses the jump of every interrupt, as
// tests/hart/README.md describes. !shouldfail: the test fails today, and CI turns red once the
// hart jumps through the table, so that the tag can go.
TEMPLATE_TEST_CASE("an interrupt in mode 3 jumps through the table", "[smijt][!shouldfail]",
                   Rv32A64, Rv64A4096, Rv64S2) {
  Machine<TestType> m;
  const uint64_t shamt = legal_shamt<TestType>();
  const uint64_t entry = kTable - (kMti << (shamt + (TestType::xlen == 32 ? 2 : 3)));
  m.store(entry, static_cast<uint32_t>(kHandler | 1));
  if (TestType::xlen == 64) m.store(entry + 4, 0);
  m.store(kHandler, kNop);
  m.write("mijt", kTable | shamt);
  m.write("mtvec", kTrap | kJumpTable);
  m.hart().pending_and_enabled_interrupts = Bits<TestType::xlen>{bit(kMti)};
  m.run(kNop);
  // Only the last check may fail: if the interrupt was not taken, this test passes, which the tag
  // reports as an error.
  if (m.read("mcause") != (bit(TestType::xlen - 1) | kMti)) return;
  CHECK(m.pc() == kHandler + 4);
}

TEST_CASE("without Smijt there is no mijt, and mtvec has no mode 3", "[smijt]") {
  Machine<Rv64None> m;
  m.write("mtvec", kTrap | kDirect);
  m.write("mtvec", kMemory | kJumpTable);
  CHECK(m.read("mtvec") == (kTrap | kDirect));
  m.run(csrrw(kMijt));
  CHECK(m.pc() == kTrap);
  CHECK(m.read("mcause") == kIllegalInstruction);
}
