#ifndef PHOENIX_OPTIMIZER_H
#define PHOENIX_OPTIMIZER_H

#include "intermediate/TACGenerator.h"

#include <iostream>
#include <string>
#include <vector>

namespace phoenix {

// One Basic Block: straight-line TAC with one entry and one exit
struct BasicBlock {
    int id;
    std::string label; // Label name or "B<id>"
    std::vector<TACInstruction> instructions;
    std::vector<int> successors;
    std::vector<int> predecessors;
    bool isEntryRoot = false; // Block 0, FUNC_BEGIN, or MAIN
};

// Complete result of Phase 6 optimization for display and Stage 7 codegen
struct OptimizationReport {
    std::vector<TACInstruction> originalTAC;
    std::vector<TACInstruction> optimizedTAC;
    std::vector<BasicBlock> basicBlocks;
    std::vector<std::string> appliedTechniques;
    std::vector<std::string> changeExplanations;
    std::string dagSummary;
};

// Phase 6: Performs local, loop, global, DAG, and machine-dependent optimizations
class Optimizer {
public:
    // Runs all optimization passes on TAC and returns the full comparison report
    OptimizationReport optimize(const std::vector<TACInstruction>& tac);

    // Builds Basic Blocks and Control Flow Graph (CFG) from TAC
    static std::vector<BasicBlock> buildCFG(const std::vector<TACInstruction>& code);

    // Printing helpers for the terminal menu and documentation
    static void printCFG(const std::vector<BasicBlock>& blocks, std::ostream& out = std::cout);
    static void printReport(const OptimizationReport& report, std::ostream& out = std::cout);

    // Literal and operand helpers (also useful for codegen and VM)
    static bool isIntLiteral(const std::string& s);
    static bool isFloatLiteral(const std::string& s);
    static bool isBoolLiteral(const std::string& s);
    static bool isStringLiteral(const std::string& s);
    static bool isCharLiteral(const std::string& s);
    static bool isConstant(const std::string& s);

private:
    std::vector<std::string> techniquesUsed;
    std::vector<std::string> explanations;
    std::string dagInfo;

    void recordTechnique(const std::string& name);
    void recordChange(const std::string& detail);

    static bool isTempVar(const std::string& s);
    static bool isGlobalVar(const std::string& s, const std::vector<TACInstruction>& code);

    // Individual optimization passes (each returns true if it changed the TAC)
    bool runConstantFolding(std::vector<TACInstruction>& code);
    bool runConstantPropagation(std::vector<TACInstruction>& code);
    bool runCopyPropagation(std::vector<TACInstruction>& code);
    bool runDAGAndCSE(std::vector<TACInstruction>& code);
    bool runLoopOptimization(std::vector<TACInstruction>& code);
    bool runGlobalOptimization(std::vector<TACInstruction>& code);
    bool runDeadCodeElimination(std::vector<TACInstruction>& code);
    bool runMachineDependentOptimization(std::vector<TACInstruction>& code);
};

} // namespace phoenix

#endif // PHOENIX_OPTIMIZER_H
