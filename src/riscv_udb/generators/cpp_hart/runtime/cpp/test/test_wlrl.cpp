// Copyright (c) V Vishnu
// SPDX-License-Identifier: BSD-3-Clause-Clear

// Illegal writes of WLRL fields. ISA manual, privileged architecture, "Write/Read Only Legal
// Values (WLRL)": an implementation may raise an illegal-instruction exception for one, which
// TRAP_ON_ILLEGAL_WLRL selects. Otherwise the field may read as anything that depends only on the
// value written and the value before; UDB's harts store 0.

#include <yaml-cpp/yaml.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <memory>
#include <string>
#include <udb/hart_factory.hxx>
#include <udb/iss_soc_model.hpp>

namespace {

  constexpr uint64_t kPc = 0x1000;
  constexpr uint32_t kScause = 0x142, kMscratch = 0x340;
  constexpr uint64_t kInterrupt = uint64_t{1} << 63;
  constexpr uint64_t kIllegalInstruction = 2;
  // scause holds an interrupt in these tests: 5 and 7 are timer interrupts, and 4 and 15 are not
  // interrupts. Exception code 14 is not defined either; an immediate can write only exceptions.
  constexpr uint64_t kBefore = kInterrupt | 5;
  constexpr uint64_t kOld = 0x1234;

  enum Funct3 : uint32_t { kCsrrw = 1, kCsrrs = 2, kCsrrc = 3, kCsrrwi = 5, kCsrrsi = 6, kCsrrci = 7 };

  // x5 is the destination, and x6 or the immediate is the source.
  constexpr uint32_t csr_instruction(Funct3 funct3, uint32_t csr, uint32_t source) {
    return csr << 20 | source << 15 | funct3 << 12 | 5 << 7 | 0x73;
  }

  class Machine {
   public:
    explicit Machine(bool trap) : m_soc(64 * 1024, 0) {
      YAML::Node config = YAML::LoadFile(UDB_RV64_RISCV_TESTS_CFG);
      config["params"]["TRAP_ON_ILLEGAL_WLRL"] = trap;
      YAML::Emitter text;
      text << config;
      m_hart.reset(udb::HartFactory::create("rv64", 0, std::string{text.c_str()}, m_soc));
      m_hart->reset(kPc);
    }

    uint64_t read(const std::string& csr) {
      return m_hart->csr(csr)->sw_read(udb::Bits<8>{64}).get();
    }
    bool write(const std::string& csr, uint64_t value) {
      return m_hart->csr(csr)->sw_write(udb::Bits<64>{value}, udb::Bits<8>{64});
    }
    // Runs one instruction with `source` in x6.
    void run(uint32_t instruction, uint64_t source = 0) {
      m_soc.write_physical_memory_32(kPc, instruction);
      m_hart->set_pc(kPc);
      m_hart->set_xreg(5, kOld);
      m_hart->set_xreg(6, source);
      m_hart->run_one();
    }
    uint64_t destination() { return m_hart->xreg(5); }
    uint64_t pc() { return m_hart->pc(); }

   private:
    udb::IssSocModel m_soc;
    std::unique_ptr<udb::HartBase<udb::IssSocModel>> m_hart;
  };

  struct IllegalWrite {
    Funct3 funct3;
    uint64_t source;
  };

  const auto kIllegalWrites = {
      IllegalWrite{kCsrrw, kInterrupt | 4}, IllegalWrite{kCsrrwi, 14},
      IllegalWrite{kCsrrs, 10},             IllegalWrite{kCsrrsi, 10},
      IllegalWrite{kCsrrc, 1},              IllegalWrite{kCsrrci, 1},
  };

  void run(Machine& machine, const IllegalWrite& test) {
    const bool immediate = test.funct3 >= kCsrrwi;
    machine.run(csr_instruction(test.funct3, kScause, immediate ? test.source : 6), test.source);
  }

}  // namespace

TEST_CASE("an illegal WLRL write traps and changes nothing", "[wlrl]") {
  const IllegalWrite test = GENERATE(values(kIllegalWrites));
  CAPTURE(test.funct3);
  Machine machine(true);
  REQUIRE(machine.write("scause", kBefore));
  REQUIRE(machine.write("mtvec", 0x2000));
  run(machine, test);
  CHECK(machine.pc() == 0x2000);
  CHECK(machine.read("mcause") == kIllegalInstruction);
  CHECK(machine.read("mepc") == kPc);
  CHECK(machine.read("scause") == kBefore);
  CHECK(machine.destination() == kOld);
}

TEST_CASE("an illegal WLRL write stores 0 without the trap", "[wlrl]") {
  const IllegalWrite test = GENERATE(values(kIllegalWrites));
  CAPTURE(test.funct3);
  Machine machine(false);
  REQUIRE(machine.write("scause", kBefore));
  run(machine, test);
  CHECK(machine.pc() == kPc + 4);
  CHECK(machine.read("scause") == 0);
  CHECK(machine.destination() == kBefore);
}

TEST_CASE("sw_write reports an illegal WLRL write only when it traps", "[wlrl]") {
  const bool trap = GENERATE(true, false);
  Machine machine(trap);
  REQUIRE(machine.write("scause", kBefore));
  CHECK(machine.write("scause", kInterrupt | 4) == !trap);
  CHECK(machine.read("scause") == (trap ? kBefore : 0));
}

TEST_CASE("legal writes are not affected", "[wlrl]") {
  const bool trap = GENERATE(true, false);
  Machine machine(trap);
  REQUIRE(machine.write("scause", kBefore));
  machine.run(csr_instruction(kCsrrw, kScause, 6), kInterrupt | 7);
  CHECK(machine.pc() == kPc + 4);
  CHECK(machine.read("scause") == (kInterrupt | 7));
  CHECK(machine.destination() == kBefore);

  // Without a WLRL field, and with an immediate.
  REQUIRE(machine.write("mscratch", 7));
  machine.run(csr_instruction(kCsrrwi, kMscratch, 9));
  CHECK(machine.pc() == kPc + 4);
  CHECK(machine.read("mscratch") == 9);
  CHECK(machine.destination() == 7);
}

TEST_CASE("a CSR write can use one register as source and destination", "[wlrl]") {
  Machine machine(true);
  REQUIRE(machine.write("mscratch", 7));
  machine.run(csr_instruction(kCsrrw, kMscratch, 5));
  CHECK(machine.read("mscratch") == kOld);
  CHECK(machine.destination() == 7);
}
