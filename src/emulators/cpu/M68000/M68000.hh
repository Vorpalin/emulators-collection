#pragma once

#include <array>
#include <cstdint>
#include <nlohmann/json.hpp>

#include "emulators/cpu/M68000/M68000Bus.hh"

/**
 * @file M68000.hh
 * @brief Motorola 68000 CPU core (used by the Sega Mega Drive).
 */

/**
 * @struct M68000State
 * @brief Serializable state of the 68000.
 */
struct M68000State {
  std::array<uint32_t, 8> d{};  ///< Data registers D0-D7.
  std::array<uint32_t, 8> a{};  ///< Address registers (a[7] = active SP).
  uint32_t usp = 0;             ///< User stack pointer.
  uint32_t ssp = 0;             ///< Supervisor stack pointer.
  uint32_t pc = 0;              ///< Address of the next instruction.
  uint16_t sr = 0x2700;         ///< Status register.
  bool stopped = false;         ///< Halted by STOP until an interrupt.
  bool halted = false;          ///< Double bus fault: CPU stopped for good.
  int irqLevel = 0;             ///< Level of the /IPL lines (0-7).
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(M68000State, d, a, usp, ssp, pc, sr, stopped,
                                   halted, irqLevel)

/**
 * @class M68000
 * @brief Instruction-level 68000 with cycle counts from the M68000 User's
 *        Manual timing tables.
 *
 * Implemented: the whole instruction set, the status register with its
 * user/supervisor stack switch, exceptions (reset, address error, illegal
 * instruction, line A/F, privilege violation, CHK, TRAPV, TRAP, divide by
 * zero, auto-vectored interrupts) and the STOP state.
 *
 * Not modelled: individual bus cycles and the prefetch queue (opcodes are
 * fetched when decoded), bus errors, the trace exception timing details.
 * execute() returns clock cycles of the 68000 (8 MHz class: the Mega Drive
 * runs it at 7.67 MHz).
 */
class M68000 {
 public:
  /** @brief Constructs the CPU. @param bus Bus (not owned). */
  explicit M68000(M68000Bus *bus) : bus_(bus) {}

  /** @brief Reset: supervisor mode, IPL 7, SSP and PC read from vectors 0/1. */
  void reset();

  /**
   * @brief Executes one instruction, or takes one pending interrupt, or burns
   *        the idle cycles of a STOPped CPU.
   * @return Clock cycles consumed.
   */
  uint32_t execute();

  /** @brief Sets the interrupt priority level on the /IPL lines (0-7). */
  void setIRQLevel(int level) { irqLevel_ = level & 7; }

  /** @brief Current state (for save states and tests). */
  M68000State getState() const;
  /** @brief Restores a state. */
  void setState(const M68000State &s);

  /** @brief Address of the next instruction. */
  uint32_t pc() const { return pc_; }
  /** @brief Status register. */
  uint16_t sr() const { return sr_; }

 private:
  /// Resolved effective address.
  struct Ea {
    int kind = 0;  ///< 0 Dn, 1 An, 2 memory, 3 immediate.
    int reg = 0;
    uint32_t addr = 0;
    uint32_t val = 0;
  };

  // Memory access with address-error detection.
  uint32_t rd(uint32_t addr, int sz);
  void wr(uint32_t addr, int sz, uint32_t v);
  uint16_t fetch();
  void push16(uint16_t v);
  void push32(uint32_t v);
  uint16_t pop16();
  uint32_t pop32();

  // Registers / status.
  void setSR(uint16_t v);
  bool supervisor() const { return (sr_ & 0x2000) != 0; }
  bool cond(int c) const;
  void setNZ(uint32_t r, int sz);
  uint32_t doAdd(uint32_t s, uint32_t d, int sz, bool useX, bool setX);
  uint32_t doSub(uint32_t s, uint32_t d, int sz, bool useX, bool setX,
                 bool keepZ);
  uint32_t doLogic(uint32_t r, int sz);
  uint8_t bcd(int kind, uint32_t s, uint32_t d);

  // Effective addresses.
  Ea ea(int mode, int reg, int sz);
  bool eaValid(int mode, int reg, uint32_t allowed) const;
  uint32_t eaRead(const Ea &e, int sz);
  void eaWrite(const Ea &e, int sz, uint32_t v);
  uint32_t eaCost(int mode, int reg, int sz) const;

  // Exceptions.
  void exception(int vector, uint32_t stackedPc, uint32_t cost);
  void addressError();
  void illegal();
  void privilege();

  // Instruction groups.
  void group0(uint16_t op);
  void move(uint16_t op);
  void group4(uint16_t op);
  void group5(uint16_t op);
  void group6(uint16_t op);
  void group8(uint16_t op);
  void groupAddSub(uint16_t op, bool add);
  void groupB(uint16_t op);
  void groupC(uint16_t op);
  void groupE(uint16_t op);
  void movem(uint16_t op);
  void bitOp(uint16_t op, bool immediate);
  uint32_t shift(int type, uint32_t v, int count, int sz);

  M68000Bus *bus_;
  std::array<uint32_t, 8> d_{};
  std::array<uint32_t, 8> a_{};
  uint32_t usp_ = 0, ssp_ = 0, pc_ = 0, ppc_ = 0;
  uint16_t sr_ = 0x2700;
  bool stopped_ = false, halted_ = false;
  int irqLevel_ = 0;
  int lastIrq_ = 0;  ///< Previous level, to detect the level-7 edge.
  uint32_t cycles_ = 0;

  bool faulted_ = false;
  uint32_t faultAddr_ = 0;
  bool faultWrite_ = false;
  bool faultFetch_ = false;
};
