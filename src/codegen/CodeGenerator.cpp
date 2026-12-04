#include "codegen/CodeGenerator.h"

#include <iomanip>
#include <unordered_set>

namespace phoenix {

// ============================================================
// TargetInstruction Formatting & Cost Model
// ============================================================

std::string TargetInstruction::toString() const {
    if (op == "LABEL")      return dest + ":";
    if (op == "FUNC_BEGIN") return "FUNC_BEGIN " + dest;
    if (op == "FUNC_END")   return "FUNC_END " + dest;
    if (op == "HALT")       return "HALT";
    if (op == "JMP")        return "    JMP " + dest;
    if (op == "JZ")         return "    JZ " + src1 + ", " + dest;
    if (op == "JNZ")        return "    JNZ " + src1 + ", " + dest;
    if (op == "PARAM_DEF")  return "    PARAM_DEF " + dest;
    if (op == "PARAM")      return "    PARAM " + src1;
    if (op == "CALL") {
        if (dest.empty()) {
            return "    CALL " + src1 + ", " + src2;
        }
        return "    CALL " + dest + ", " + src1 + ", " + src2;
    }
    if (op == "RET") {
        return src1.empty() ? "    RET" : ("    RET " + src1);
    }
    if (op == "ALLOC")      return "    ALLOC " + dest + ", " + src1;
    if (op == "LOAD_ARR")   return "    LOAD_ARR " + dest + ", " + src1 + "[" + src2 + "]";
    if (op == "STORE_ARR")  return "    STORE_ARR " + dest + "[" + src1 + "], " + src2;
    if (op == "INPUT")      return "    INPUT " + dest;
    if (op == "INPUT_ARR")  return "    INPUT_ARR " + dest + "[" + src1 + "]";
    if (op == "PRINT")      return "    PRINT " + src1;
    if (op == "LOAD" || op == "STORE" || op == "MOV" || op == "NOT" || op == "NEG") {
        return "    " + op + " " + dest + ", " + src1;
    }

    // Binary ALU and comparison instructions: OP dest, src1, src2
    return "    " + op + " " + dest + ", " + src1 + ", " + src2;
}

int CodeGenerator::computeInstructionCost(const std::string& op, const std::string& src1) {
    if (op == "LABEL" || op == "FUNC_BEGIN" || op == "FUNC_END" || op == "HALT") {
        return 0;
    }
    if (op == "LOAD") {
        // Loading a constant immediate costs 1; loading from memory costs 2
        return Optimizer::isConstant(src1) ? 1 : 2;
    }
    if (op == "STORE" || op == "JMP" || op == "JZ" || op == "JNZ" ||
        op == "PARAM" || op == "PARAM_DEF" || op == "CALL" || op == "RET" ||
        op == "INPUT" || op == "INPUT_ARR" || op == "PRINT") {
        return 2;
    }
    if (op == "MUL" || op == "DIV" || op == "MOD" ||
        op == "ALLOC" || op == "LOAD_ARR" || op == "STORE_ARR") {
        return 3;
    }
    // Register-to-register ALU & comparisons (MOV, ADD, SUB, CMP_*, AND, OR, NOT, NEG)
    return 1;
}

void CodeGenerator::printTargetCode(const std::vector<TargetInstruction>& code,
                                    int totalCost,
                                    int spillCount,
                                    std::ostream& out) {
    out << "=== TARGET CODE (8-Register Machine: R0-R7) ===\n";
    for (const TargetInstruction& instr : code) {
        std::string text = instr.toString();
        out << std::left << std::setw(42) << text
            << " ; cost=" << instr.cost << "\n";
    }
    out << "\nTotal Instructions : " << code.size() << "\n";
    out << "Total Cost         : " << totalCost << "\n";
    out << "Register Spills    : " << spillCount << "\n";
}

// ============================================================
// Register Allocator (R0 - R7)
// ============================================================

CodeGenerator::CodeGenerator()
    : totalCost(0), spillCount(0), ageCounter(0), protectedReg1(-1), protectedReg2(-1) {
    resetRegisters();
}

void CodeGenerator::resetRegisters() {
    for (int i = 0; i < NUM_REGISTERS; i++) {
        regContents[i] = "";
        regDirty[i] = false;
        regAge[i] = 0;
    }
    varToReg.clear();
    ageCounter = 0;
    protectedReg1 = -1;
    protectedReg2 = -1;
}

void CodeGenerator::clearRegister(int regIdx) {
    if (regIdx < 0 || regIdx >= NUM_REGISTERS) return;
    if (!regContents[regIdx].empty()) {
        varToReg.erase(regContents[regIdx]);
        regContents[regIdx] = "";
    }
    regDirty[regIdx] = false;
}

void CodeGenerator::flushDirtyRegisters() {
    // Save any unsaved register values to memory before branches, calls, or block exits
    for (int i = 0; i < NUM_REGISTERS; i++) {
        if (regDirty[i] && !regContents[i].empty()) {
            emit("STORE", regContents[i], regName(i));
            regDirty[i] = false;
        }
    }
}

std::string CodeGenerator::regName(int idx) const {
    return "R" + std::to_string(idx);
}

void CodeGenerator::emit(const std::string& op,
                         const std::string& dest,
                         const std::string& src1,
                         const std::string& src2,
                         DataType type) {
    int cost = computeInstructionCost(op, src1);
    targetCode.push_back({op, dest, src1, src2, cost, type});
    totalCost += cost;
}

static bool isTemporaryName(const std::string& s) {
    if ((int)s.size() < 2 || s[0] != 't') return false;
    for (int i = 1; i < (int)s.size(); i++) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

int CodeGenerator::allocateReg(const std::string& ownerName, bool markDirty) {
    // 1. If ownerName is already in a register, reuse that register
    auto existing = varToReg.find(ownerName);
    if (existing != varToReg.end()) {
        int r = existing->second;
        regDirty[r] = markDirty;
        regAge[r] = ++ageCounter;
        return r;
    }

    // 2. Look for an empty register first
    for (int i = 0; i < NUM_REGISTERS; i++) {
        if (regContents[i].empty()) {
            regContents[i] = ownerName;
            regDirty[i] = markDirty;
            regAge[i] = ++ageCounter;
            if (!ownerName.empty()) {
                varToReg[ownerName] = i;
            }
            return i;
        }
    }

    // 3. No free register: pick the least-recently-used non-protected register
    // (prefer clean registers first so we avoid unnecessary spills)
    int victim = -1;
    for (int i = 0; i < NUM_REGISTERS; i++) {
        if (i == protectedReg1 || i == protectedReg2) continue;
        if (!regDirty[i]) {
            if (victim == -1 || regAge[i] < regAge[victim]) {
                victim = i;
            }
        }
    }
    if (victim == -1) {
        for (int i = 0; i < NUM_REGISTERS; i++) {
            if (i == protectedReg1 || i == protectedReg2) continue;
            if (victim == -1 || regAge[i] < regAge[victim]) {
                victim = i;
            }
        }
    }

    // If the victim register holds a modified temporary, spill it to memory first
    if (regDirty[victim] && !regContents[victim].empty()) {
        emit("STORE", regContents[victim], regName(victim));
        spillCount++;
    }

    clearRegister(victim);
    regContents[victim] = ownerName;
    regDirty[victim] = markDirty;
    regAge[victim] = ++ageCounter;
    if (!ownerName.empty()) {
        varToReg[ownerName] = victim;
    }
    return victim;
}

int CodeGenerator::getRegForRead(const std::string& operand) {
    // If operand is a variable already cached in a register, reuse it without LOAD
    if (!Optimizer::isConstant(operand)) {
        auto it = varToReg.find(operand);
        if (it != varToReg.end()) {
            regAge[it->second] = ++ageCounter;
            return it->second;
        }
    }

    // Otherwise allocate a register and load the constant or memory variable into it
    std::string tag = Optimizer::isConstant(operand) ? ("__const:" + operand) : operand;
    auto constIt = varToReg.find(tag);
    if (constIt != varToReg.end()) {
        regAge[constIt->second] = ++ageCounter;
        return constIt->second;
    }

    int reg = allocateReg(tag, false);
    emit("LOAD", regName(reg), operand);
    return reg;
}

void CodeGenerator::invalidateVar(const std::string& name) {
    auto it = varToReg.find(name);
    if (it != varToReg.end()) {
        clearRegister(it->second);
    }
}

// ============================================================
// DAG-Based Basic Block Scheduling
// ============================================================

static bool isPureBlockOp(const std::string& op) {
    return op == "=" || op == "+" || op == "-" || op == "*" || op == "/" || op == "%" ||
           op == ">" || op == "<" || op == ">=" || op == "<=" || op == "==" || op == "!=" ||
           op == "AND" || op == "OR" || op == "NOT" || op == "UMINUS";
}

static void collectReadsWrites(const TACInstruction& instr,
                               std::vector<std::string>& reads,
                               std::string& writes) {
    reads.clear();
    writes = instr.result;
    if (!instr.arg1.empty() && !Optimizer::isConstant(instr.arg1)) {
        reads.push_back(instr.arg1);
    }
    if (!instr.arg2.empty() && !Optimizer::isConstant(instr.arg2)) {
        reads.push_back(instr.arg2);
    }
}

std::vector<TACInstruction> CodeGenerator::scheduleBlockByDAG(
    const std::vector<TACInstruction>& blockInstrs) {
    std::vector<TACInstruction> result;
    int n = (int)blockInstrs.size();
    int idx = 0;

    while (idx < n) {
        if (!isPureBlockOp(blockInstrs[idx].op)) {
            result.push_back(blockInstrs[idx]);
            idx++;
            continue;
        }

        // Collect a maximal pure segment [start .. end)
        int start = idx;
        while (idx < n && isPureBlockOp(blockInstrs[idx].op)) {
            idx++;
        }
        int segLen = idx - start;
        if (segLen <= 1) {
            result.push_back(blockInstrs[start]);
            continue;
        }

        // Build dependency DAG edges i -> j (i must run before j)
        std::vector<std::vector<int>> adj(segLen);
        std::vector<int> inDegree(segLen, 0);

        for (int i = 0; i < segLen; i++) {
            std::vector<std::string> readsI;
            std::string writeI;
            collectReadsWrites(blockInstrs[start + i], readsI, writeI);

            for (int j = i + 1; j < segLen; j++) {
                std::vector<std::string> readsJ;
                std::string writeJ;
                collectReadsWrites(blockInstrs[start + j], readsJ, writeJ);

                bool dep = false;
                // RAW: j reads what i writes
                for (const std::string& r : readsJ) {
                    if (r == writeI) dep = true;
                }
                // WAR: j writes what i reads
                for (const std::string& r : readsI) {
                    if (r == writeJ) dep = true;
                }
                // WAW: both write the same variable
                if (!writeI.empty() && writeI == writeJ) {
                    dep = true;
                }

                if (dep) {
                    adj[i].push_back(j);
                    inDegree[j]++;
                }
            }
        }

        // Compute DAG depth from each node to prioritize deeper expression trees first
        std::vector<int> depth(segLen, 1);
        for (int i = segLen - 1; i >= 0; i--) {
            for (int nxt : adj[i]) {
                if (depth[nxt] + 1 > depth[i]) {
                    depth[i] = depth[nxt] + 1;
                }
            }
        }

        // Topological schedule choosing the ready node with greatest DAG depth
        std::vector<bool> done(segLen, false);
        for (int step = 0; step < segLen; step++) {
            int best = -1;
            for (int i = 0; i < segLen; i++) {
                if (!done[i] && inDegree[i] == 0) {
                    if (best == -1 || depth[i] > depth[best]) {
                        best = i;
                    }
                }
            }
            done[best] = true;
            result.push_back(blockInstrs[start + best]);
            for (int nxt : adj[best]) {
                inDegree[nxt]--;
            }
        }
    }

    return result;
}

// ============================================================
// Instruction Selection & Generation
// ============================================================

static std::string mapBinaryOp(const std::string& tacOp) {
    if (tacOp == "+")   return "ADD";
    if (tacOp == "-")   return "SUB";
    if (tacOp == "*")   return "MUL";
    if (tacOp == "/")   return "DIV";
    if (tacOp == "%")   return "MOD";
    if (tacOp == ">")   return "CMP_GT";
    if (tacOp == "<")   return "CMP_LT";
    if (tacOp == ">=")  return "CMP_GE";
    if (tacOp == "<=")  return "CMP_LE";
    if (tacOp == "==")  return "CMP_EQ";
    if (tacOp == "!=")  return "CMP_NE";
    if (tacOp == "AND") return "AND";
    if (tacOp == "OR")  return "OR";
    return tacOp;
}

void CodeGenerator::translateInstruction(const TACInstruction& instr) {
    const std::string& op = instr.op;

    if (op == "LABEL") {
        emit("LABEL", instr.result);
        return;
    }
    if (op == "FUNC_BEGIN") {
        emit("FUNC_BEGIN", instr.result, "", "", instr.dataType);
        return;
    }
    if (op == "FUNC_END") {
        emit("FUNC_END", instr.result);
        return;
    }
    if (op == "HALT") {
        emit("HALT");
        return;
    }
    if (op == "GOTO") {
        flushDirtyRegisters();
        emit("JMP", instr.result);
        return;
    }
    if (op == "IF_FALSE") {
        int rCond = getRegForRead(instr.arg1);
        flushDirtyRegisters();
        emit("JZ", instr.result, regName(rCond));
        return;
    }
    if (op == "IF_TRUE") {
        int rCond = getRegForRead(instr.arg1);
        flushDirtyRegisters();
        emit("JNZ", instr.result, regName(rCond));
        return;
    }
    if (op == "PARAM_DEF") {
        emit("PARAM_DEF", instr.result, "", "", instr.dataType);
        invalidateVar(instr.result);
        return;
    }
    if (op == "PARAM") {
        int rArg = getRegForRead(instr.arg1);
        emit("PARAM", "", regName(rArg));
        return;
    }
    if (op == "CALL") {
        // Save all dirty temporaries before CALL so values survive across the function call
        flushDirtyRegisters();
        for (int i = 0; i < NUM_REGISTERS; i++) {
            clearRegister(i);
        }

        std::string destRegStr = "";
        int destReg = -1;
        if (!instr.result.empty()) {
            destReg = allocateReg(instr.result, true);
            destRegStr = regName(destReg);
        }
        emit("CALL", destRegStr, instr.arg1, instr.arg2, instr.dataType);

        if (destReg != -1 && !isTemporaryName(instr.result)) {
            emit("STORE", instr.result, regName(destReg));
            regDirty[destReg] = false;
        }
        return;
    }
    if (op == "RET") {
        if (instr.arg1.empty()) {
            emit("RET");
        } else {
            int rVal = getRegForRead(instr.arg1);
            emit("RET", "", regName(rVal));
        }
        return;
    }
    if (op == "ALLOC") {
        int rSize = getRegForRead(instr.arg1);
        emit("ALLOC", instr.result, regName(rSize), "", instr.dataType);
        return;
    }
    if (op == "ARR_LOAD") {
        int rIdx = getRegForRead(instr.arg2);
        protectedReg1 = rIdx;
        int rDest = allocateReg(instr.result, true);
        protectedReg1 = -1;
        emit("LOAD_ARR", regName(rDest), instr.arg1, regName(rIdx), instr.dataType);
        if (!isTemporaryName(instr.result)) {
            emit("STORE", instr.result, regName(rDest));
            regDirty[rDest] = false;
        }
        return;
    }
    if (op == "ARR_STORE") {
        int rIdx = getRegForRead(instr.arg1);
        protectedReg1 = rIdx;
        int rVal = getRegForRead(instr.arg2);
        protectedReg1 = -1;
        emit("STORE_ARR", instr.result, regName(rIdx), regName(rVal), instr.dataType);
        return;
    }
    if (op == "INPUT") {
        invalidateVar(instr.result);
        emit("INPUT", instr.result, "", "", instr.dataType);
        return;
    }
    if (op == "INPUT_ARR") {
        int rIdx = getRegForRead(instr.arg1);
        emit("INPUT_ARR", instr.result, regName(rIdx), "", instr.dataType);
        return;
    }
    if (op == "PRINT") {
        int rVal = getRegForRead(instr.arg1);
        emit("PRINT", "", regName(rVal), "", instr.dataType);
        return;
    }
    if (op == "=") {
        int rSrc = getRegForRead(instr.arg1);
        if (isTemporaryName(instr.result)) {
            protectedReg1 = rSrc;
            int rDest = allocateReg(instr.result, true);
            protectedReg1 = -1;
            if (rDest != rSrc) {
                emit("MOV", regName(rDest), regName(rSrc));
            }
        } else {
            // User variable: store directly to memory and keep cached in rSrc
            emit("STORE", instr.result, regName(rSrc));
            invalidateVar(instr.result);
        }
        return;
    }
    if (op == "UMINUS" || op == "NOT") {
        int rSrc = getRegForRead(instr.arg1);
        protectedReg1 = rSrc;
        int rDest = allocateReg(instr.result, true);
        protectedReg1 = -1;
        std::string targetOp = (op == "UMINUS") ? "NEG" : "NOT";
        emit(targetOp, regName(rDest), regName(rSrc));
        if (!isTemporaryName(instr.result)) {
            emit("STORE", instr.result, regName(rDest));
            regDirty[rDest] = false;
        }
        return;
    }

    // Binary arithmetic, relational, and logical operations
    int rLeft = getRegForRead(instr.arg1);
    protectedReg1 = rLeft;
    int rRight = getRegForRead(instr.arg2);
    protectedReg2 = rRight;
    int rDest = allocateReg(instr.result, true);
    protectedReg1 = -1;
    protectedReg2 = -1;
    emit(mapBinaryOp(op), regName(rDest), regName(rLeft), regName(rRight), instr.dataType);

    if (!isTemporaryName(instr.result)) {
        emit("STORE", instr.result, regName(rDest));
        regDirty[rDest] = false;
    }
}

void CodeGenerator::translateBlock(const BasicBlock& block) {
    // Reset register cache at the start of every basic block so branches/loops stay consistent
    resetRegisters();

    std::vector<TACInstruction> scheduled = scheduleBlockByDAG(block.instructions);
    for (const TACInstruction& instr : scheduled) {
        translateInstruction(instr);
    }

    // Flush any remaining dirty temporaries before falling through to the next block
    if (!scheduled.empty()) {
        const std::string& lastOp = scheduled.back().op;
        if (lastOp != "GOTO" && lastOp != "IF_FALSE" && lastOp != "IF_TRUE" &&
            lastOp != "RET" && lastOp != "HALT" && lastOp != "FUNC_END") {
            flushDirtyRegisters();
        }
    }
}

std::vector<TargetInstruction> CodeGenerator::generate(const std::vector<TACInstruction>& tac) {
    targetCode.clear();
    totalCost = 0;
    spillCount = 0;
    resetRegisters();

    std::vector<BasicBlock> blocks = Optimizer::buildCFG(tac);
    for (const BasicBlock& block : blocks) {
        translateBlock(block);
    }

    return targetCode;
}

} // namespace phoenix
