#include "vm/VirtualMachine.h"

#include <sstream>

namespace phoenix {

// ============================================================
// Value Formatting & Conversion Helpers
// ============================================================

double Value::asNumber() const {
    if (type == DataType::FLOAT) return floatVal;
    return (double)intVal;
}

std::string Value::toString() const {
    switch (type) {
        case DataType::NUM:
            return std::to_string(intVal);
        case DataType::FLOAT: {
            std::ostringstream oss;
            oss << floatVal;
            return oss.str();
        }
        case DataType::CHAR:
            return std::string(1, charVal);
        case DataType::TEXT:
            return textVal;
        case DataType::BOOL:
            return boolVal ? "TRUE" : "FALSE";
        default:
            return "";
    }
}

// ============================================================
// VirtualMachine Memory & Register Helpers
// ============================================================

VirtualMachine::VirtualMachine() {}

int VirtualMachine::parseRegIndex(const std::string& operand) const {
    if ((int)operand.size() == 2 && operand[0] == 'R' &&
        operand[1] >= '0' && operand[1] <= '7') {
        return operand[1] - '0';
    }
    return -1;
}

Value VirtualMachine::parseLiteral(const std::string& operand) const {
    Value v;
    if (operand == "TRUE") {
        v.type = DataType::BOOL;
        v.boolVal = true;
        return v;
    }
    if (operand == "FALSE") {
        v.type = DataType::BOOL;
        v.boolVal = false;
        return v;
    }
    if (Optimizer::isStringLiteral(operand)) {
        v.type = DataType::TEXT;
        v.textVal = operand.substr(1, operand.size() - 2);
        return v;
    }
    if (Optimizer::isCharLiteral(operand)) {
        v.type = DataType::CHAR;
        std::string inner = operand.substr(1, operand.size() - 2);
        if (inner == "\\n")      v.charVal = '\n';
        else if (inner == "\\t") v.charVal = '\t';
        else if (inner == "\\r") v.charVal = '\r';
        else if (inner == "\\0") v.charVal = '\0';
        else                     v.charVal = inner.empty() ? '\0' : inner[0];
        return v;
    }
    if (Optimizer::isFloatLiteral(operand)) {
        v.type = DataType::FLOAT;
        v.floatVal = std::stod(operand);
        return v;
    }
    // Integer literal
    v.type = DataType::NUM;
    v.intVal = std::stoll(operand);
    return v;
}

Value VirtualMachine::readOperand(const std::string& operand) const {
    int regIdx = parseRegIndex(operand);
    if (regIdx >= 0) {
        return regs[regIdx];
    }
    if (Optimizer::isConstant(operand)) {
        return parseLiteral(operand);
    }
    return readVar(operand);
}

Value VirtualMachine::readVar(const std::string& name) const {
    if (!callStack.empty()) {
        const CallFrame& top = callStack.back();
        auto it = top.localVars.find(name);
        if (it != top.localVars.end()) {
            return it->second;
        }
    }
    auto git = globalVars.find(name);
    if (git != globalVars.end()) {
        return git->second;
    }
    return Value();
}

void VirtualMachine::writeVar(const std::string& name, const Value& val) {
    // Before entering MAIN, writes initialize global memory
    if (callStack.empty()) {
        globalVars[name] = val;
        return;
    }
    // If the variable already exists in global memory (and not shadowed locally), update global
    if (callStack.back().localVars.find(name) == callStack.back().localVars.end() &&
        globalVars.find(name) != globalVars.end()) {
        globalVars[name] = val;
        return;
    }
    callStack.back().localVars[name] = val;
}

void VirtualMachine::allocArray(const std::string& name, int size, DataType elemType) {
    Value defaultVal;
    defaultVal.type = elemType;
    std::vector<Value> arr(size > 0 ? size : 0, defaultVal);

    if (callStack.empty()) {
        globalArrays[name] = arr;
    } else {
        callStack.back().localArrays[name] = arr;
    }
}

bool VirtualMachine::readArray(const std::string& name, int index, Value& outVal) {
    std::vector<Value>* arrPtr = nullptr;
    if (!callStack.empty()) {
        auto it = callStack.back().localArrays.find(name);
        if (it != callStack.back().localArrays.end()) {
            arrPtr = &(it->second);
        }
    }
    if (!arrPtr) {
        auto git = globalArrays.find(name);
        if (git != globalArrays.end()) {
            arrPtr = &(git->second);
        }
    }

    if (!arrPtr) {
        runtimeError = "Runtime Error: Array '" + name + "' not found";
        return false;
    }
    if (index < 0 || index >= (int)arrPtr->size()) {
        runtimeError = "Runtime Error: Array index " + std::to_string(index) +
                       " out of bounds for '" + name + "' (size " +
                       std::to_string(arrPtr->size()) + ")";
        return false;
    }
    outVal = (*arrPtr)[index];
    return true;
}

bool VirtualMachine::writeArray(const std::string& name, int index, const Value& val) {
    std::vector<Value>* arrPtr = nullptr;
    if (!callStack.empty()) {
        auto it = callStack.back().localArrays.find(name);
        if (it != callStack.back().localArrays.end()) {
            arrPtr = &(it->second);
        }
    }
    if (!arrPtr) {
        auto git = globalArrays.find(name);
        if (git != globalArrays.end()) {
            arrPtr = &(git->second);
        }
    }

    if (!arrPtr) {
        runtimeError = "Runtime Error: Array '" + name + "' not found";
        return false;
    }
    if (index < 0 || index >= (int)arrPtr->size()) {
        runtimeError = "Runtime Error: Array index " + std::to_string(index) +
                       " out of bounds for '" + name + "' (size " +
                       std::to_string(arrPtr->size()) + ")";
        return false;
    }
    (*arrPtr)[index] = val;
    return true;
}

// ============================================================
// Arithmetic, Relational, Logical & Input Execution
// ============================================================

bool VirtualMachine::executeBinary(const TargetInstruction& instr) {
    int destReg = parseRegIndex(instr.dest);
    Value left = readOperand(instr.src1);
    Value right = readOperand(instr.src2);
    Value res;

    const std::string& op = instr.op;

    if (op == "ADD") {
        if (left.type == DataType::TEXT || right.type == DataType::TEXT) {
            res.type = DataType::TEXT;
            res.textVal = left.toString() + right.toString();
        } else if (left.type == DataType::FLOAT || right.type == DataType::FLOAT) {
            res.type = DataType::FLOAT;
            res.floatVal = left.asNumber() + right.asNumber();
        } else {
            res.type = DataType::NUM;
            res.intVal = left.intVal + right.intVal;
        }
    } else if (op == "SUB") {
        if (left.type == DataType::FLOAT || right.type == DataType::FLOAT) {
            res.type = DataType::FLOAT;
            res.floatVal = left.asNumber() - right.asNumber();
        } else {
            res.type = DataType::NUM;
            res.intVal = left.intVal - right.intVal;
        }
    } else if (op == "MUL") {
        if (left.type == DataType::FLOAT || right.type == DataType::FLOAT) {
            res.type = DataType::FLOAT;
            res.floatVal = left.asNumber() * right.asNumber();
        } else {
            res.type = DataType::NUM;
            res.intVal = left.intVal * right.intVal;
        }
    } else if (op == "DIV") {
        if (left.type == DataType::FLOAT || right.type == DataType::FLOAT) {
            if (right.asNumber() == 0.0) {
                runtimeError = "Runtime Error: Division by zero";
                return false;
            }
            res.type = DataType::FLOAT;
            res.floatVal = left.asNumber() / right.asNumber();
        } else {
            if (right.intVal == 0) {
                runtimeError = "Runtime Error: Division by zero";
                return false;
            }
            res.type = DataType::NUM;
            res.intVal = left.intVal / right.intVal;
        }
    } else if (op == "MOD") {
        if (right.intVal == 0) {
            runtimeError = "Runtime Error: Modulo by zero";
            return false;
        }
        res.type = DataType::NUM;
        res.intVal = left.intVal % right.intVal;
    } else if (op == "CMP_GT" || op == "CMP_LT" || op == "CMP_GE" || op == "CMP_LE") {
        res.type = DataType::BOOL;
        if (left.type == DataType::CHAR && right.type == DataType::CHAR) {
            if (op == "CMP_GT")      res.boolVal = left.charVal > right.charVal;
            else if (op == "CMP_LT") res.boolVal = left.charVal < right.charVal;
            else if (op == "CMP_GE") res.boolVal = left.charVal >= right.charVal;
            else                     res.boolVal = left.charVal <= right.charVal;
        } else {
            double a = left.asNumber();
            double b = right.asNumber();
            if (op == "CMP_GT")      res.boolVal = a > b;
            else if (op == "CMP_LT") res.boolVal = a < b;
            else if (op == "CMP_GE") res.boolVal = a >= b;
            else                     res.boolVal = a <= b;
        }
    } else if (op == "CMP_EQ" || op == "CMP_NE") {
        res.type = DataType::BOOL;
        bool eq = false;
        if (left.type == DataType::TEXT || right.type == DataType::TEXT) {
            eq = (left.textVal == right.textVal);
        } else if (left.type == DataType::CHAR && right.type == DataType::CHAR) {
            eq = (left.charVal == right.charVal);
        } else if (left.type == DataType::BOOL && right.type == DataType::BOOL) {
            eq = (left.boolVal == right.boolVal);
        } else {
            eq = (left.asNumber() == right.asNumber());
        }
        res.boolVal = (op == "CMP_EQ") ? eq : !eq;
    } else if (op == "AND") {
        res.type = DataType::BOOL;
        res.boolVal = left.boolVal && right.boolVal;
    } else if (op == "OR") {
        res.type = DataType::BOOL;
        res.boolVal = left.boolVal || right.boolVal;
    }

    regs[destReg] = res;
    return true;
}

Value VirtualMachine::readFromInput(DataType expectedType, std::istream& in) {
    Value v;
    v.type = (expectedType == DataType::UNKNOWN) ? DataType::NUM : expectedType;

    std::string token;
    if (!(in >> token)) {
        return v;
    }

    if (v.type == DataType::NUM) {
        try { v.intVal = std::stoll(token); } catch (...) { v.intVal = 0; }
    } else if (v.type == DataType::FLOAT) {
        try { v.floatVal = std::stod(token); } catch (...) { v.floatVal = 0.0; }
    } else if (v.type == DataType::CHAR) {
        v.charVal = token.empty() ? '\0' : token[0];
    } else if (v.type == DataType::BOOL) {
        v.boolVal = (token == "TRUE" || token == "true" || token == "1");
    } else if (v.type == DataType::TEXT) {
        v.textVal = token;
    }
    return v;
}

// ============================================================
// Main Fetch-Decode-Execute Loop
// ============================================================

bool VirtualMachine::execute(const std::vector<TargetInstruction>& code,
                             std::istream& in,
                             std::ostream& out,
                             bool trace) {
    for (int i = 0; i < CodeGenerator::NUM_REGISTERS; i++) {
        regs[i] = Value();
    }
    globalVars.clear();
    globalArrays.clear();
    callStack.clear();
    pendingParams.clear();
    runtimeError.clear();

    // Index all labels and function entry points for O(1) jumps
    std::unordered_map<std::string, int> labelPC;
    for (int i = 0; i < (int)code.size(); i++) {
        if (code[i].op == "LABEL" || code[i].op == "FUNC_BEGIN") {
            labelPC[code[i].dest] = i;
        }
    }

    int pc = 0;
    int steps = 0;
    bool mainEntered = false;

    while (pc >= 0 && pc < (int)code.size()) {
        steps++;
        if (steps > MAX_STEPS) {
            runtimeError = "Runtime Error: Exceeded maximum step limit (possible infinite loop)";
            return false;
        }

        const TargetInstruction& instr = code[pc];
        if (trace) {
            out << "[VM pc=" << pc << "] " << instr.toString() << "\n";
        }

        const std::string& op = instr.op;

        if (op == "HALT") {
            return true;
        }
        if (op == "LABEL") {
            // Entering MAIN creates the main local frame so globals stay separate
            if (instr.dest == "MAIN" && !mainEntered) {
                callStack.push_back(CallFrame());
                mainEntered = true;
            }
            pc++;
            continue;
        }
        if (op == "FUNC_BEGIN" || op == "FUNC_END") {
            pc++;
            continue;
        }
        if (op == "LOAD") {
            int rDest = parseRegIndex(instr.dest);
            regs[rDest] = readOperand(instr.src1);
            pc++;
            continue;
        }
        if (op == "MOV") {
            int rDest = parseRegIndex(instr.dest);
            int rSrc = parseRegIndex(instr.src1);
            regs[rDest] = regs[rSrc];
            pc++;
            continue;
        }
        if (op == "STORE") {
            int rSrc = parseRegIndex(instr.src1);
            writeVar(instr.dest, regs[rSrc]);
            pc++;
            continue;
        }
        if (op == "ALLOC") {
            int size = (int)readOperand(instr.src1).intVal;
            allocArray(instr.dest, size, instr.dataType);
            pc++;
            continue;
        }
        if (op == "LOAD_ARR") {
            int rDest = parseRegIndex(instr.dest);
            int idx = (int)readOperand(instr.src2).intVal;
            Value elem;
            if (!readArray(instr.src1, idx, elem)) return false;
            regs[rDest] = elem;
            pc++;
            continue;
        }
        if (op == "STORE_ARR") {
            int idx = (int)readOperand(instr.src1).intVal;
            Value val = readOperand(instr.src2);
            if (!writeArray(instr.dest, idx, val)) return false;
            pc++;
            continue;
        }
        if (op == "NEG") {
            int rDest = parseRegIndex(instr.dest);
            Value val = readOperand(instr.src1);
            if (val.type == DataType::FLOAT) val.floatVal = -val.floatVal;
            else val.intVal = -val.intVal;
            regs[rDest] = val;
            pc++;
            continue;
        }
        if (op == "NOT") {
            int rDest = parseRegIndex(instr.dest);
            Value val = readOperand(instr.src1);
            val.type = DataType::BOOL;
            val.boolVal = !val.boolVal;
            regs[rDest] = val;
            pc++;
            continue;
        }
        if (op == "JMP") {
            pc = labelPC[instr.dest];
            continue;
        }
        if (op == "JZ") {
            Value cond = readOperand(instr.src1);
            if (!cond.boolVal) {
                pc = labelPC[instr.dest];
            } else {
                pc++;
            }
            continue;
        }
        if (op == "JNZ") {
            Value cond = readOperand(instr.src1);
            if (cond.boolVal) {
                pc = labelPC[instr.dest];
            } else {
                pc++;
            }
            continue;
        }
        if (op == "PARAM") {
            pendingParams.push_back(readOperand(instr.src1));
            pc++;
            continue;
        }
        if (op == "CALL") {
            int nArgs = std::stoi(instr.src2);
            CallFrame frame;
            frame.returnPC = pc + 1;
            frame.destReg = instr.dest.empty() ? -1 : parseRegIndex(instr.dest);
            for (int i = 0; i < CodeGenerator::NUM_REGISTERS; i++) {
                frame.savedRegs[i] = regs[i];
            }

            // Move the last nArgs pushed arguments into this call's frame
            int start = (int)pendingParams.size() - nArgs;
            if (start < 0) start = 0;
            for (int i = start; i < (int)pendingParams.size(); i++) {
                frame.incomingArgs.push_back(pendingParams[i]);
            }
            pendingParams.resize(start);

            callStack.push_back(frame);
            pc = labelPC[instr.src1];
            continue;
        }
        if (op == "PARAM_DEF") {
            CallFrame& frame = callStack.back();
            if (frame.nextArgIndex < (int)frame.incomingArgs.size()) {
                frame.localVars[instr.dest] = frame.incomingArgs[frame.nextArgIndex];
                frame.nextArgIndex++;
            }
            pc++;
            continue;
        }
        if (op == "RET") {
            Value retVal;
            bool hasRet = !instr.src1.empty();
            if (hasRet) {
                retVal = readOperand(instr.src1);
            }

            CallFrame finished = callStack.back();
            callStack.pop_back();

            // Restore caller registers and place return value in destReg
            for (int i = 0; i < CodeGenerator::NUM_REGISTERS; i++) {
                regs[i] = finished.savedRegs[i];
            }
            if (hasRet && finished.destReg >= 0) {
                regs[finished.destReg] = retVal;
            }
            pc = finished.returnPC;
            continue;
        }
        if (op == "INPUT") {
            Value v = readFromInput(instr.dataType, in);
            writeVar(instr.dest, v);
            pc++;
            continue;
        }
        if (op == "INPUT_ARR") {
            int idx = (int)readOperand(instr.src1).intVal;
            Value v = readFromInput(instr.dataType, in);
            if (!writeArray(instr.dest, idx, v)) return false;
            pc++;
            continue;
        }
        if (op == "PRINT") {
            Value v = readOperand(instr.src1);
            out << v.toString() << "\n";
            pc++;
            continue;
        }

        // Binary ALU or comparison instruction
        if (!executeBinary(instr)) {
            return false;
        }
        pc++;
    }

    return true;
}

} // namespace phoenix
