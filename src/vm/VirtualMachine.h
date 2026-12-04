#ifndef PHOENIX_VIRTUAL_MACHINE_H
#define PHOENIX_VIRTUAL_MACHINE_H

#include "codegen/CodeGenerator.h"

#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

namespace phoenix {

// Runtime value stored in VM registers, variables, and arrays
struct Value {
    DataType type = DataType::NUM;
    long long intVal = 0;
    double floatVal = 0.0;
    char charVal = '\0';
    std::string textVal;
    bool boolVal = false;

    double asNumber() const;
    std::string toString() const;
};

// Activation record pushed onto the call stack on each FUNCTION call
struct CallFrame {
    int returnPC = -1;
    int destReg = -1;
    Value savedRegs[CodeGenerator::NUM_REGISTERS];
    std::vector<Value> incomingArgs;
    int nextArgIndex = 0;
    std::unordered_map<std::string, Value> localVars;
    std::unordered_map<std::string, std::vector<Value>> localArrays;
};

// Phase 7: Executes the generated target instructions in a simulated 8-register VM
class VirtualMachine {
public:
    static const int MAX_STEPS = 1000000;

    VirtualMachine();

    // Runs targetCode using the provided input and output streams
    bool execute(const std::vector<TargetInstruction>& code,
                 std::istream& in = std::cin,
                 std::ostream& out = std::cout,
                 bool trace = false);

    const std::string& getRuntimeError() const { return runtimeError; }
    bool hasError() const { return !runtimeError.empty(); }

private:
    Value regs[CodeGenerator::NUM_REGISTERS];
    std::unordered_map<std::string, Value> globalVars;
    std::unordered_map<std::string, std::vector<Value>> globalArrays;
    std::vector<CallFrame> callStack;
    std::vector<Value> pendingParams;
    std::string runtimeError;

    // Helpers for reading/writing registers, literals, variables, and arrays
    int parseRegIndex(const std::string& operand) const;
    Value parseLiteral(const std::string& operand) const;
    Value readOperand(const std::string& operand) const;
    Value readVar(const std::string& name) const;
    void writeVar(const std::string& name, const Value& val);

    void allocArray(const std::string& name, int size, DataType elemType);
    bool readArray(const std::string& name, int index, Value& outVal);
    bool writeArray(const std::string& name, int index, const Value& val);

    bool executeBinary(const TargetInstruction& instr);
    Value readFromInput(DataType expectedType, std::istream& in);
};

} // namespace phoenix

#endif // PHOENIX_VIRTUAL_MACHINE_H
