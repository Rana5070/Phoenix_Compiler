#ifndef PHOENIX_CODE_GENERATOR_H
#define PHOENIX_CODE_GENERATOR_H

#include "intermediate/TACGenerator.h"
#include "optimization/Optimizer.h"

#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

namespace phoenix {

// One instruction in Phoenix's custom 8-register target instruction set
struct TargetInstruction {
    std::string op;
    std::string dest;
    std::string src1;
    std::string src2;
    int cost = 1;
    DataType dataType = DataType::UNKNOWN;

    std::string toString() const;
};

// Phase 7: Translates optimized TAC into target machine instructions
// using DAG-based basic-block scheduling, instruction cost tracking,
// and an 8-register allocator (R0 - R7).
class CodeGenerator {
public:
    static const int NUM_REGISTERS = 8; // R0 .. R7

    CodeGenerator();

    // Generates target instructions from TAC (usually the optimized TAC)
    std::vector<TargetInstruction> generate(const std::vector<TACInstruction>& tac);

    const std::vector<TargetInstruction>& getTargetCode() const { return targetCode; }
    int getTotalCost() const { return totalCost; }
    int getSpillCount() const { return spillCount; }

    // Calculates the cost of any TAC sequence if translated directly (for comparison)
    static int computeInstructionCost(const std::string& op, const std::string& src1 = "");
    static void printTargetCode(const std::vector<TargetInstruction>& code,
                                int totalCost,
                                int spillCount,
                                std::ostream& out = std::cout);

private:
    std::vector<TargetInstruction> targetCode;
    int totalCost;
    int spillCount;

    // Register allocator state for the current basic block
    std::string regContents[NUM_REGISTERS]; // Variable/constant currently in R0..R7 ("" if free)
    bool regDirty[NUM_REGISTERS];           // True if register holds an unsaved temp/value
    int regAge[NUM_REGISTERS];              // Used for simple LRU victim selection on spills
    int ageCounter;
    int protectedReg1;                      // Registers pinned for the current instruction
    int protectedReg2;

    // Tracks which register currently holds a variable/temp ("" if only in memory)
    std::unordered_map<std::string, int> varToReg;

    void resetRegisters();
    void clearRegister(int regIdx);
    void flushDirtyRegisters();
    void emit(const std::string& op,
              const std::string& dest = "",
              const std::string& src1 = "",
              const std::string& src2 = "",
              DataType type = DataType::UNKNOWN);

    // Register allocation helpers
    std::string regName(int idx) const;
    int allocateReg(const std::string& ownerName, bool markDirty);
    int getRegForRead(const std::string& operand);
    void invalidateVar(const std::string& name);

    // DAG-based basic block scheduling (reorders independent pure instructions)
    std::vector<TACInstruction> scheduleBlockByDAG(const std::vector<TACInstruction>& blockInstrs);

    // Translates one basic block and one TAC instruction
    void translateBlock(const BasicBlock& block);
    void translateInstruction(const TACInstruction& instr);
};

} // namespace phoenix

#endif // PHOENIX_CODE_GENERATOR_H
