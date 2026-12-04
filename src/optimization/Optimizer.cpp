#include "optimization/Optimizer.h"

#include <cmath>
#include <queue>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace phoenix {

// ============================================================
// Literal, Temp, and Global Helpers
// ============================================================

bool Optimizer::isIntLiteral(const std::string& s) {
    if (s.empty()) return false;
    int start = (s[0] == '-') ? 1 : 0;
    if (start >= (int)s.size()) return false;
    for (int i = start; i < (int)s.size(); i++) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

bool Optimizer::isFloatLiteral(const std::string& s) {
    if (s.empty()) return false;
    int start = (s[0] == '-') ? 1 : 0;
    if (start >= (int)s.size()) return false;
    bool seenDot = false;
    int digits = 0;
    for (int i = start; i < (int)s.size(); i++) {
        if (s[i] == '.') {
            if (seenDot) return false;
            seenDot = true;
        } else if (s[i] >= '0' && s[i] <= '9') {
            digits++;
        } else {
            return false;
        }
    }
    return seenDot && digits > 0;
}

bool Optimizer::isBoolLiteral(const std::string& s) {
    return s == "TRUE" || s == "FALSE";
}

bool Optimizer::isStringLiteral(const std::string& s) {
    return (int)s.size() >= 2 && s.front() == '"' && s.back() == '"';
}

bool Optimizer::isCharLiteral(const std::string& s) {
    return (int)s.size() >= 3 && s.front() == '\'' && s.back() == '\'';
}

bool Optimizer::isConstant(const std::string& s) {
    return isIntLiteral(s) || isFloatLiteral(s) || isBoolLiteral(s) ||
           isStringLiteral(s) || isCharLiteral(s);
}

bool Optimizer::isTempVar(const std::string& s) {
    if ((int)s.size() < 2 || s[0] != 't') return false;
    for (int i = 1; i < (int)s.size(); i++) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

static std::unordered_set<std::string> collectGlobalVars(const std::vector<TACInstruction>& code) {
    std::unordered_set<std::string> globals;
    // Everything declared before the first GOTO MAIN / FUNC_BEGIN is global
    for (const TACInstruction& instr : code) {
        if (instr.op == "GOTO" && instr.result == "MAIN") break;
        if (instr.op == "FUNC_BEGIN") break;
        if (instr.op == "LABEL" && instr.result == "MAIN") break;
        if (!instr.result.empty() && instr.op != "LABEL") {
            globals.insert(instr.result);
        }
    }
    return globals;
}

bool Optimizer::isGlobalVar(const std::string& s, const std::vector<TACInstruction>& code) {
    return collectGlobalVars(code).count(s) > 0;
}

static bool isPureComputationOp(const std::string& op) {
    return op == "=" || op == "+" || op == "-" || op == "*" || op == "/" || op == "%" ||
           op == ">" || op == "<" || op == ">=" || op == "<=" || op == "==" || op == "!=" ||
           op == "AND" || op == "OR" || op == "NOT" || op == "UMINUS";
}

static std::vector<std::string> getUsedOperands(const TACInstruction& instr) {
    std::vector<std::string> uses;
    auto addIfVar = [&](const std::string& s) {
        if (!s.empty() && !Optimizer::isIntLiteral(s) && !Optimizer::isFloatLiteral(s) &&
            !Optimizer::isBoolLiteral(s) && !Optimizer::isStringLiteral(s) &&
            !Optimizer::isCharLiteral(s)) {
            uses.push_back(s);
        }
    };

    if (instr.op == "ARR_LOAD") {
        addIfVar(instr.arg1);
        addIfVar(instr.arg2);
    } else if (instr.op == "ARR_STORE") {
        addIfVar(instr.arg1);
        addIfVar(instr.arg2);
    } else if (instr.op == "INPUT_ARR") {
        addIfVar(instr.arg1);
    } else if (instr.op == "CALL") {
        // arg1 is function name, arg2 is arg count (not variable reads)
    } else if (instr.op == "ALLOC") {
        addIfVar(instr.arg1);
    } else if (instr.op != "LABEL" && instr.op != "GOTO" &&
               instr.op != "FUNC_BEGIN" && instr.op != "FUNC_END" &&
               instr.op != "PARAM_DEF" && instr.op != "HALT" && instr.op != "NOP") {
        addIfVar(instr.arg1);
        addIfVar(instr.arg2);
    }
    return uses;
}

static std::string getDefinedVar(const TACInstruction& instr) {
    if (instr.op == "=" || isPureComputationOp(instr.op) ||
        instr.op == "ARR_LOAD" || instr.op == "CALL" ||
        instr.op == "INPUT" || instr.op == "PARAM_DEF" || instr.op == "ALLOC") {
        return instr.result;
    }
    return "";
}

void Optimizer::recordTechnique(const std::string& name) {
    for (const std::string& t : techniquesUsed) {
        if (t == name) return;
    }
    techniquesUsed.push_back(name);
}

void Optimizer::recordChange(const std::string& detail) {
    explanations.push_back(detail);
}

// ============================================================
// 1 & 2. Basic Block Identification & Control Flow Graph (CFG)
// ============================================================

std::vector<BasicBlock> Optimizer::buildCFG(const std::vector<TACInstruction>& code) {
    std::vector<BasicBlock> blocks;
    if (code.empty()) return blocks;

    int n = (int)code.size();
    std::vector<bool> isLeader(n, false);
    isLeader[0] = true;

    for (int i = 0; i < n; i++) {
        const std::string& op = code[i].op;
        if (op == "LABEL" || op == "FUNC_BEGIN") {
            isLeader[i] = true;
        }
        if (op == "GOTO" || op == "IF_FALSE" || op == "IF_TRUE" ||
            op == "RET" || op == "HALT" || op == "FUNC_END") {
            if (i + 1 < n) {
                isLeader[i + 1] = true;
            }
        }
    }

    // Group instructions from each leader until the next leader
    std::unordered_map<std::string, int> labelToBlock;
    for (int i = 0; i < n; i++) {
        if (isLeader[i]) {
            BasicBlock b;
            b.id = (int)blocks.size();
            if (code[i].op == "LABEL" || code[i].op == "FUNC_BEGIN") {
                b.label = code[i].result;
                labelToBlock[b.label] = b.id;
            } else {
                b.label = "B" + std::to_string(b.id);
            }
            if (b.id == 0 || code[i].op == "FUNC_BEGIN" ||
                (code[i].op == "LABEL" && code[i].result == "MAIN")) {
                b.isEntryRoot = true;
            }
            blocks.push_back(b);
        }
        blocks.back().instructions.push_back(code[i]);
    }

    // Add directed edges between Basic Blocks
    auto addEdge = [&](int from, int to) {
        if (from < 0 || to < 0 || to >= (int)blocks.size()) return;
        for (int s : blocks[from].successors) {
            if (s == to) return;
        }
        blocks[from].successors.push_back(to);
        blocks[to].predecessors.push_back(from);
    };

    for (int i = 0; i < (int)blocks.size(); i++) {
        if (blocks[i].instructions.empty()) continue;
        const TACInstruction& last = blocks[i].instructions.back();

        if (last.op == "GOTO") {
            auto it = labelToBlock.find(last.result);
            if (it != labelToBlock.end()) addEdge(i, it->second);
        } else if (last.op == "IF_FALSE" || last.op == "IF_TRUE") {
            auto it = labelToBlock.find(last.result);
            if (it != labelToBlock.end()) addEdge(i, it->second);
            if (i + 1 < (int)blocks.size() &&
                blocks[i + 1].instructions.front().op != "FUNC_BEGIN") {
                addEdge(i, i + 1);
            }
        } else if (last.op == "RET" || last.op == "HALT" || last.op == "FUNC_END") {
            // End of control flow path in this function/program
        } else {
            if (i + 1 < (int)blocks.size() &&
                blocks[i + 1].instructions.front().op != "FUNC_BEGIN") {
                addEdge(i, i + 1);
            }
        }
    }

    return blocks;
}

void Optimizer::printCFG(const std::vector<BasicBlock>& blocks, std::ostream& out) {
    out << "Control Flow Graph (" << blocks.size() << " Basic Blocks):\n";
    for (const BasicBlock& b : blocks) {
        out << "  [Block " << b.id << " : " << b.label << "]  -> Successors: ";
        if (b.successors.empty()) {
            out << "(none)";
        } else {
            for (int i = 0; i < (int)b.successors.size(); i++) {
                if (i > 0) out << ", ";
                out << "B" << b.successors[i];
            }
        }
        out << "\n";
        for (const TACInstruction& instr : b.instructions) {
            out << "      " << instr.toString() << "\n";
        }
    }
}

// ============================================================
// 3. Constant Folding
// ============================================================

static std::string formatDouble(double val) {
    std::ostringstream oss;
    oss << val;
    std::string s = oss.str();
    if (s.find('.') == std::string::npos) {
        s += ".0";
    }
    return s;
}

bool Optimizer::runConstantFolding(std::vector<TACInstruction>& code) {
    bool changed = false;

    for (int i = 0; i < (int)code.size(); i++) {
        TACInstruction& instr = code[i];

        // Fold constant conditional branches: IF_FALSE TRUE / IF_FALSE FALSE
        if (instr.op == "IF_FALSE" && isBoolLiteral(instr.arg1)) {
            std::string before = instr.toString();
            if (instr.arg1 == "TRUE") {
                instr.op = "NOP";
                instr.arg1 = "";
                instr.result = "";
                recordTechnique("Constant Folding");
                recordChange("[Constant Folding] Removed always-false branch: " + before);
            } else {
                instr.op = "GOTO";
                instr.arg1 = "";
                recordTechnique("Constant Folding");
                recordChange("[Constant Folding] " + before + " --> " + instr.toString());
            }
            changed = true;
            continue;
        }
        if (instr.op == "IF_TRUE" && isBoolLiteral(instr.arg1)) {
            std::string before = instr.toString();
            if (instr.arg1 == "FALSE") {
                instr.op = "NOP";
                instr.arg1 = "";
                instr.result = "";
                recordTechnique("Constant Folding");
                recordChange("[Constant Folding] Removed never-taken branch: " + before);
            } else {
                instr.op = "GOTO";
                instr.arg1 = "";
                recordTechnique("Constant Folding");
                recordChange("[Constant Folding] " + before + " --> " + instr.toString());
            }
            changed = true;
            continue;
        }

        // Fold unary constant operations
        if (instr.op == "UMINUS" && (isIntLiteral(instr.arg1) || isFloatLiteral(instr.arg1))) {
            std::string before = instr.toString();
            std::string val = (instr.arg1[0] == '-') ? instr.arg1.substr(1) : ("-" + instr.arg1);
            instr.op = "=";
            instr.arg1 = val;
            recordTechnique("Constant Folding");
            recordChange("[Constant Folding] " + before + " --> " + instr.toString());
            changed = true;
            continue;
        }
        if (instr.op == "NOT" && isBoolLiteral(instr.arg1)) {
            std::string before = instr.toString();
            instr.op = "=";
            instr.arg1 = (instr.arg1 == "TRUE") ? "FALSE" : "TRUE";
            recordTechnique("Constant Folding");
            recordChange("[Constant Folding] " + before + " --> " + instr.toString());
            changed = true;
            continue;
        }

        // Fold binary constant operations
        if (!isConstant(instr.arg1) || !isConstant(instr.arg2)) {
            continue;
        }

        std::string folded;
        bool canFold = false;

        // String concatenation: "Hello " + "Phoenix"
        if (instr.op == "+" && isStringLiteral(instr.arg1) && isStringLiteral(instr.arg2)) {
            std::string a = instr.arg1.substr(1, instr.arg1.size() - 2);
            std::string b = instr.arg2.substr(1, instr.arg2.size() - 2);
            folded = "\"" + a + b + "\"";
            canFold = true;
        }
        // Boolean logic: TRUE AND FALSE
        else if ((instr.op == "AND" || instr.op == "OR") &&
                 isBoolLiteral(instr.arg1) && isBoolLiteral(instr.arg2)) {
            bool a = (instr.arg1 == "TRUE");
            bool b = (instr.arg2 == "TRUE");
            bool res = (instr.op == "AND") ? (a && b) : (a || b);
            folded = res ? "TRUE" : "FALSE";
            canFold = true;
        }
        // Equality on booleans/strings/chars
        else if ((instr.op == "==" || instr.op == "!=") &&
                 ((isBoolLiteral(instr.arg1) && isBoolLiteral(instr.arg2)) ||
                  (isStringLiteral(instr.arg1) && isStringLiteral(instr.arg2)) ||
                  (isCharLiteral(instr.arg1) && isCharLiteral(instr.arg2)))) {
            bool eq = (instr.arg1 == instr.arg2);
            folded = ((instr.op == "==") ? eq : !eq) ? "TRUE" : "FALSE";
            canFold = true;
        }
        // Integer arithmetic and comparisons
        else if (isIntLiteral(instr.arg1) && isIntLiteral(instr.arg2)) {
            long long a = std::stoll(instr.arg1);
            long long b = std::stoll(instr.arg2);
            if (instr.op == "+")      { folded = std::to_string(a + b); canFold = true; }
            else if (instr.op == "-") { folded = std::to_string(a - b); canFold = true; }
            else if (instr.op == "*") { folded = std::to_string(a * b); canFold = true; }
            else if (instr.op == "/" && b != 0) { folded = std::to_string(a / b); canFold = true; }
            else if (instr.op == "%" && b != 0) { folded = std::to_string(a % b); canFold = true; }
            else if (instr.op == ">")  { folded = (a > b) ? "TRUE" : "FALSE"; canFold = true; }
            else if (instr.op == "<")  { folded = (a < b) ? "TRUE" : "FALSE"; canFold = true; }
            else if (instr.op == ">=") { folded = (a >= b) ? "TRUE" : "FALSE"; canFold = true; }
            else if (instr.op == "<=") { folded = (a <= b) ? "TRUE" : "FALSE"; canFold = true; }
            else if (instr.op == "==") { folded = (a == b) ? "TRUE" : "FALSE"; canFold = true; }
            else if (instr.op == "!=") { folded = (a != b) ? "TRUE" : "FALSE"; canFold = true; }
        }
        // Float or mixed NUM/FLOAT arithmetic and comparisons
        else if ((isIntLiteral(instr.arg1) || isFloatLiteral(instr.arg1)) &&
                 (isIntLiteral(instr.arg2) || isFloatLiteral(instr.arg2))) {
            double a = std::stod(instr.arg1);
            double b = std::stod(instr.arg2);
            if (instr.op == "+")      { folded = formatDouble(a + b); canFold = true; }
            else if (instr.op == "-") { folded = formatDouble(a - b); canFold = true; }
            else if (instr.op == "*") { folded = formatDouble(a * b); canFold = true; }
            else if (instr.op == "/" && b != 0.0) { folded = formatDouble(a / b); canFold = true; }
            else if (instr.op == ">")  { folded = (a > b) ? "TRUE" : "FALSE"; canFold = true; }
            else if (instr.op == "<")  { folded = (a < b) ? "TRUE" : "FALSE"; canFold = true; }
            else if (instr.op == ">=") { folded = (a >= b) ? "TRUE" : "FALSE"; canFold = true; }
            else if (instr.op == "<=") { folded = (a <= b) ? "TRUE" : "FALSE"; canFold = true; }
            else if (instr.op == "==") { folded = (a == b) ? "TRUE" : "FALSE"; canFold = true; }
            else if (instr.op == "!=") { folded = (a != b) ? "TRUE" : "FALSE"; canFold = true; }
        }

        if (canFold) {
            std::string before = instr.toString();
            instr.op = "=";
            instr.arg1 = folded;
            instr.arg2 = "";
            recordTechnique("Constant Folding");
            recordChange("[Constant Folding] " + before + " --> " + instr.toString());
            changed = true;
        }
    }

    // Remove NOPs created by folded branches
    std::vector<TACInstruction> cleaned;
    for (const TACInstruction& instr : code) {
        if (instr.op != "NOP") cleaned.push_back(instr);
    }
    code = cleaned;
    return changed;
}

// ============================================================
// 4. Constant Propagation (Within Basic Blocks)
// ============================================================

bool Optimizer::runConstantPropagation(std::vector<TACInstruction>& code) {
    bool changed = false;
    std::unordered_set<std::string> globals = collectGlobalVars(code);
    std::vector<BasicBlock> blocks = buildCFG(code);
    std::vector<TACInstruction> outCode;

    for (BasicBlock& b : blocks) {
        std::unordered_map<std::string, std::string> constMap;

        for (TACInstruction& instr : b.instructions) {
            auto replaceArg = [&](std::string& arg, bool allowed) {
                if (!allowed || arg.empty()) return;
                auto it = constMap.find(arg);
                if (it != constMap.end() && it->second != arg) {
                    std::string old = arg;
                    arg = it->second;
                    recordTechnique("Constant Propagation");
                    recordChange("[Constant Propagation] Replaced '" + old + "' with " + arg);
                    changed = true;
                }
            };

            // Replace read operands with known constant values
            bool isCallOrAlloc = (instr.op == "CALL" || instr.op == "LABEL" ||
                                  instr.op == "GOTO" || instr.op == "FUNC_BEGIN" ||
                                  instr.op == "FUNC_END" || instr.op == "PARAM_DEF" ||
                                  instr.op == "INPUT" || instr.op == "HALT");
            if (!isCallOrAlloc) {
                replaceArg(instr.arg1, instr.op != "ARR_LOAD");
                replaceArg(instr.arg2, true);
            }

            // Update or invalidate constant knowledge after definition / CALL
            if (instr.op == "CALL") {
                for (const std::string& g : globals) {
                    constMap.erase(g);
                }
            }
            if (instr.op == "=" && isConstant(instr.arg1)) {
                constMap[instr.result] = instr.arg1;
            } else {
                std::string def = getDefinedVar(instr);
                if (!def.empty()) {
                    constMap.erase(def);
                }
            }

            outCode.push_back(instr);
        }
    }

    code = outCode;
    return changed;
}

// ============================================================
// 5. Copy Propagation (Within Basic Blocks)
// ============================================================

bool Optimizer::runCopyPropagation(std::vector<TACInstruction>& code) {
    bool changed = false;
    std::unordered_set<std::string> globals = collectGlobalVars(code);
    std::vector<BasicBlock> blocks = buildCFG(code);
    std::vector<TACInstruction> outCode;

    for (BasicBlock& b : blocks) {
        std::unordered_map<std::string, std::string> copyMap;

        auto resolveCopy = [&](const std::string& name) {
            std::string cur = name;
            int guard = 0;
            while (copyMap.count(cur) && guard < 20) {
                cur = copyMap[cur];
                guard++;
            }
            return cur;
        };

        auto invalidate = [&](const std::string& var) {
            copyMap.erase(var);
            std::vector<std::string> toErase;
            for (const auto& kv : copyMap) {
                if (kv.second == var) {
                    toErase.push_back(kv.first);
                }
            }
            for (const std::string& k : toErase) {
                copyMap.erase(k);
            }
        };

        for (TACInstruction& instr : b.instructions) {
            bool skipArgs = (instr.op == "CALL" || instr.op == "LABEL" ||
                             instr.op == "GOTO" || instr.op == "FUNC_BEGIN" ||
                             instr.op == "FUNC_END" || instr.op == "PARAM_DEF" ||
                             instr.op == "INPUT" || instr.op == "HALT");

            if (!skipArgs) {
                if (!instr.arg1.empty() && instr.op != "ARR_LOAD" && !isConstant(instr.arg1)) {
                    std::string rep = resolveCopy(instr.arg1);
                    if (rep != instr.arg1) {
                        recordTechnique("Copy Propagation");
                        recordChange("[Copy Propagation] Replaced '" + instr.arg1 + "' with '" + rep + "'");
                        instr.arg1 = rep;
                        changed = true;
                    }
                }
                if (!instr.arg2.empty() && !isConstant(instr.arg2)) {
                    std::string rep = resolveCopy(instr.arg2);
                    if (rep != instr.arg2) {
                        recordTechnique("Copy Propagation");
                        recordChange("[Copy Propagation] Replaced '" + instr.arg2 + "' with '" + rep + "'");
                        instr.arg2 = rep;
                        changed = true;
                    }
                }
            }

            if (instr.op == "CALL") {
                for (const std::string& g : globals) {
                    invalidate(g);
                }
            }

            std::string def = getDefinedVar(instr);
            if (!def.empty()) {
                invalidate(def);
                // Record x = y when y is another variable (not constant, not self)
                if (instr.op == "=" && !isConstant(instr.arg1) && instr.arg1 != instr.result) {
                    copyMap[instr.result] = instr.arg1;
                }
            }

            outCode.push_back(instr);
        }
    }

    code = outCode;
    return changed;
}

// ============================================================
// 6. DAG-Based Optimization & Common Subexpression Elimination (CSE)
// ============================================================

bool Optimizer::runDAGAndCSE(std::vector<TACInstruction>& code) {
    bool changed = false;
    std::unordered_set<std::string> globals = collectGlobalVars(code);
    std::vector<BasicBlock> blocks = buildCFG(code);
    std::vector<TACInstruction> outCode;

    int dagMergedCount = 0;

    for (BasicBlock& b : blocks) {
        // Version numbers ensure an expression isn't reused after one of its inputs changes
        std::unordered_map<std::string, int> varVersion;
        std::unordered_map<std::string, std::string> exprToHolder;

        auto getVersioned = [&](const std::string& operand) {
            if (isConstant(operand)) return operand;
            return operand + "#" + std::to_string(varVersion[operand]);
        };

        auto isBinaryCSEOp = [](const std::string& op) {
            return op == "+" || op == "-" || op == "*" || op == "/" || op == "%" ||
                   op == ">" || op == "<" || op == ">=" || op == "<=" ||
                   op == "==" || op == "!=" || op == "AND" || op == "OR";
        };

        for (TACInstruction& instr : b.instructions) {
            if (instr.op == "CALL") {
                for (const std::string& g : globals) {
                    varVersion[g]++;
                }
            }

            std::string def = getDefinedVar(instr);
            auto invalidateHolder = [&](const std::string& varName) {
                if (varName.empty()) return;
                std::vector<std::string> staleKeys;
                for (const auto& kv : exprToHolder) {
                    if (kv.second == varName) {
                        staleKeys.push_back(kv.first);
                    }
                }
                for (const std::string& sk : staleKeys) {
                    exprToHolder.erase(sk);
                }
            };

            if (isBinaryCSEOp(instr.op) || instr.op == "UMINUS" || instr.op == "NOT") {
                std::string k1 = getVersioned(instr.arg1);
                std::string k2 = instr.arg2.empty() ? "" : getVersioned(instr.arg2);
                std::string exprKey = instr.op + "|" + k1 + "|" + k2;

                // Check commutative equivalent for +, *, ==, !=, AND, OR
                std::string altKey = "";
                if (instr.op == "+" || instr.op == "*" || instr.op == "==" ||
                    instr.op == "!=" || instr.op == "AND" || instr.op == "OR") {
                    altKey = instr.op + "|" + k2 + "|" + k1;
                }

                std::string holder = "";
                if (exprToHolder.count(exprKey)) {
                    holder = exprToHolder[exprKey];
                } else if (!altKey.empty() && exprToHolder.count(altKey)) {
                    holder = exprToHolder[altKey];
                }

                // Invalidate any older expression previously held by instr.result
                invalidateHolder(def);

                if (!holder.empty() && holder != instr.result) {
                    std::string before = instr.toString();
                    instr.op = "=";
                    instr.arg1 = holder;
                    instr.arg2 = "";
                    varVersion[instr.result]++;
                    dagMergedCount++;
                    recordTechnique("DAG-Based Optimization");
                    recordTechnique("Common Subexpression Elimination");
                    recordChange("[DAG / CSE] " + before + " --> " + instr.toString());
                    changed = true;
                } else {
                    varVersion[instr.result]++;
                    if (instr.result != instr.arg1 && instr.result != instr.arg2) {
                        exprToHolder[exprKey] = instr.result;
                    }
                }
            } else {
                invalidateHolder(def);
                if (!def.empty()) {
                    varVersion[def]++;
                }
            }

            outCode.push_back(instr);
        }
    }

    if (dagMergedCount > 0) {
        dagInfo = "DAG value-numbering merged " + std::to_string(dagMergedCount) +
                  " duplicate subexpression(s) across basic blocks.";
    }
    code = outCode;
    return changed;
}

// ============================================================
// 7. Loop Optimization (Loop-Invariant Code Motion)
// ============================================================

bool Optimizer::runLoopOptimization(std::vector<TACInstruction>& code) {
    bool changed = false;
    std::unordered_set<std::string> globals = collectGlobalVars(code);

    // Map each label to its instruction index
    std::unordered_map<std::string, int> labelIndex;
    for (int i = 0; i < (int)code.size(); i++) {
        if (code[i].op == "LABEL") {
            labelIndex[code[i].result] = i;
        }
    }

    // Find a backward jump (loop back-edge) and hoist pure invariant temp computations
    for (int endIdx = 0; endIdx < (int)code.size(); endIdx++) {
        if (code[endIdx].op != "GOTO" && code[endIdx].op != "IF_TRUE") {
            continue;
        }
        auto it = labelIndex.find(code[endIdx].result);
        if (it == labelIndex.end()) continue;

        int startIdx = it->second;
        if (startIdx >= endIdx) continue; // Not a backward jump

        // Make sure the loop stays within one function
        bool crossesFunc = false;
        for (int k = startIdx; k <= endIdx; k++) {
            if (code[k].op == "FUNC_BEGIN" || code[k].op == "FUNC_END") {
                crossesFunc = true;
                break;
            }
        }
        if (crossesFunc) continue;

        // Collect all variables modified inside the loop and count definitions
        std::unordered_map<std::string, int> defCount;
        bool hasCallInLoop = false;
        for (int k = startIdx; k <= endIdx; k++) {
            if (code[k].op == "CALL") hasCallInLoop = true;
            std::string def = getDefinedVar(code[k]);
            if (!def.empty()) {
                defCount[def]++;
            }
        }

        auto isLoopInvariantOperand = [&](const std::string& opnd) {
            if (opnd.empty() || isConstant(opnd)) return true;
            if (hasCallInLoop && globals.count(opnd)) return false;
            return defCount.find(opnd) == defCount.end();
        };

        std::vector<int> toHoist;
        for (int k = startIdx + 1; k < endIdx; k++) {
            const TACInstruction& instr = code[k];
            if (!isPureComputationOp(instr.op) || instr.op == "=") continue;

            // Only hoist pure temporary computations defined once in the loop
            if (!isTempVar(instr.result) || defCount[instr.result] != 1) continue;

            // Never hoist division/modulo unless divisor is a non-zero constant
            if ((instr.op == "/" || instr.op == "%") &&
                !(isIntLiteral(instr.arg2) && std::stoll(instr.arg2) != 0) &&
                !(isFloatLiteral(instr.arg2) && std::stod(instr.arg2) != 0.0)) {
                continue;
            }

            if (isLoopInvariantOperand(instr.arg1) && isLoopInvariantOperand(instr.arg2)) {
                toHoist.push_back(k);
            }
        }

        if (!toHoist.empty()) {
            std::unordered_set<int> hoistSet(toHoist.begin(), toHoist.end());
            std::vector<TACInstruction> newCode;

            for (int i = 0; i < startIdx; i++) {
                newCode.push_back(code[i]);
            }
            for (int idx : toHoist) {
                newCode.push_back(code[idx]);
                recordTechnique("Loop Optimization (LICM)");
                recordChange("[Loop Optimization] Hoisted loop-invariant instruction before " +
                             code[startIdx].result + ": " + code[idx].toString());
            }
            for (int i = startIdx; i < (int)code.size(); i++) {
                if (!hoistSet.count(i)) {
                    newCode.push_back(code[i]);
                }
            }

            code = newCode;
            changed = true;
            break; // Restart label indexing cleanly after modifying code
        }
    }

    return changed;
}

// ============================================================
// 8. Global Optimization (CFG Reachability & Global Liveness DCE)
// ============================================================

bool Optimizer::runGlobalOptimization(std::vector<TACInstruction>& code) {
    bool changed = false;
    std::unordered_set<std::string> globals = collectGlobalVars(code);
    std::vector<BasicBlock> blocks = buildCFG(code);
    if (blocks.empty()) return false;

    // Part A: Unreachable Basic Block Elimination via BFS from entry roots
    std::vector<bool> reachable(blocks.size(), false);
    std::queue<int> q;
    for (int i = 0; i < (int)blocks.size(); i++) {
        if (blocks[i].isEntryRoot) {
            reachable[i] = true;
            q.push(i);
        }
    }
    while (!q.empty()) {
        int cur = q.front();
        q.pop();
        for (int succ : blocks[cur].successors) {
            if (!reachable[succ]) {
                reachable[succ] = true;
                q.push(succ);
            }
        }
    }

    bool removedUnreachable = false;
    std::vector<TACInstruction> afterReach;
    for (int i = 0; i < (int)blocks.size(); i++) {
        if (reachable[i]) {
            for (const TACInstruction& instr : blocks[i].instructions) {
                afterReach.push_back(instr);
            }
        } else {
            // Preserve FUNC_END boundary if its function was active
            for (const TACInstruction& instr : blocks[i].instructions) {
                if (instr.op == "FUNC_END") {
                    afterReach.push_back(instr);
                } else {
                    removedUnreachable = true;
                    recordTechnique("Global Optimization");
                    recordChange("[Global Optimization] Removed unreachable instruction: " +
                                 instr.toString());
                }
            }
        }
    }
    if (removedUnreachable) {
        code = afterReach;
        blocks = buildCFG(code);
        changed = true;
    }

    // Part B: Iterative Global Liveness Analysis (IN / OUT per Basic Block)
    int numBlocks = (int)blocks.size();
    std::vector<std::unordered_set<std::string>> useSet(numBlocks), defSet(numBlocks);
    std::vector<std::unordered_set<std::string>> inSet(numBlocks), outSet(numBlocks);

    for (int i = 0; i < numBlocks; i++) {
        for (const TACInstruction& instr : blocks[i].instructions) {
            for (const std::string& u : getUsedOperands(instr)) {
                if (!defSet[i].count(u)) {
                    useSet[i].insert(u);
                }
            }
            std::string d = getDefinedVar(instr);
            if (!d.empty()) {
                defSet[i].insert(d);
            }
        }
    }

    bool livenessChanged = true;
    while (livenessChanged) {
        livenessChanged = false;
        for (int i = numBlocks - 1; i >= 0; i--) {
            std::unordered_set<std::string> newOut;
            for (int succ : blocks[i].successors) {
                for (const std::string& v : inSet[succ]) {
                    newOut.insert(v);
                }
            }
            std::unordered_set<std::string> newIn = useSet[i];
            for (const std::string& v : newOut) {
                if (!defSet[i].count(v)) {
                    newIn.insert(v);
                }
            }
            if (newOut != outSet[i] || newIn != inSet[i]) {
                outSet[i] = newOut;
                inSet[i] = newIn;
                livenessChanged = true;
            }
        }
    }

    // Global Dead Code Elimination using OUT[B]
    std::vector<TACInstruction> afterGlobalDCE;
    for (int i = 0; i < numBlocks; i++) {
        std::unordered_set<std::string> live = outSet[i];
        std::vector<bool> keep(blocks[i].instructions.size(), true);

        for (int j = (int)blocks[i].instructions.size() - 1; j >= 0; j--) {
            const TACInstruction& instr = blocks[i].instructions[j];
            std::string def = getDefinedVar(instr);

            // Only eliminate pure local/temporary writes that are never live afterward
            bool canEliminate = !def.empty() && !globals.count(def) &&
                                (isPureComputationOp(instr.op) || instr.op == "ARR_LOAD") &&
                                !live.count(def);

            if (canEliminate) {
                keep[j] = false;
                recordTechnique("Global Optimization");
                recordTechnique("Dead Code Elimination");
                recordChange("[Global DCE] Removed dead assignment: " + instr.toString());
                changed = true;
                continue;
            }

            if (!def.empty()) {
                live.erase(def);
            }
            for (const std::string& u : getUsedOperands(instr)) {
                live.insert(u);
            }
        }

        for (int j = 0; j < (int)blocks[i].instructions.size(); j++) {
            if (keep[j]) {
                afterGlobalDCE.push_back(blocks[i].instructions[j]);
            }
        }
    }

    code = afterGlobalDCE;
    return changed;
}

// ============================================================
// 9. Dead Code Elimination (Unused Labels)
// ============================================================

bool Optimizer::runDeadCodeElimination(std::vector<TACInstruction>& code) {
    bool changed = false;

    std::unordered_set<std::string> referencedLabels;
    referencedLabels.insert("MAIN");
    for (const TACInstruction& instr : code) {
        if (instr.op == "GOTO" || instr.op == "IF_FALSE" || instr.op == "IF_TRUE") {
            referencedLabels.insert(instr.result);
        }
    }

    std::vector<TACInstruction> outCode;
    for (const TACInstruction& instr : code) {
        if (instr.op == "LABEL" && !referencedLabels.count(instr.result)) {
            recordTechnique("Dead Code Elimination");
            recordChange("[Dead Code Elimination] Removed unreferenced label: " + instr.result);
            changed = true;
            continue;
        }
        outCode.push_back(instr);
    }

    code = outCode;
    return changed;
}

// ============================================================
// 10. Machine-Dependent Optimization (Peephole & Strength Reduction)
// ============================================================

bool Optimizer::runMachineDependentOptimization(std::vector<TACInstruction>& code) {
    bool changed = false;

    // 1. Algebraic simplifications and strength reduction
    for (TACInstruction& instr : code) {
        std::string before = instr.toString();
        bool modified = false;

        if (instr.op == "+") {
            if (instr.arg2 == "0" || instr.arg2 == "0.0") {
                instr.op = "="; instr.arg2 = ""; modified = true;
            } else if (instr.arg1 == "0" || instr.arg1 == "0.0") {
                instr.op = "="; instr.arg1 = instr.arg2; instr.arg2 = ""; modified = true;
            }
        } else if (instr.op == "-") {
            if (instr.arg2 == "0" || instr.arg2 == "0.0") {
                instr.op = "="; instr.arg2 = ""; modified = true;
            } else if (instr.arg1 == instr.arg2 && !instr.arg1.empty()) {
                instr.op = "=";
                instr.arg1 = (instr.dataType == DataType::FLOAT) ? "0.0" : "0";
                instr.arg2 = "";
                modified = true;
            }
        } else if (instr.op == "*") {
            if (instr.arg2 == "1" || instr.arg2 == "1.0") {
                instr.op = "="; instr.arg2 = ""; modified = true;
            } else if (instr.arg1 == "1" || instr.arg1 == "1.0") {
                instr.op = "="; instr.arg1 = instr.arg2; instr.arg2 = ""; modified = true;
            } else if (instr.arg2 == "0" || instr.arg1 == "0") {
                instr.op = "="; instr.arg1 = "0"; instr.arg2 = ""; modified = true;
            } else if (instr.arg2 == "2" && !isConstant(instr.arg1)) {
                // Strength reduction: x * 2 -> x + x
                instr.op = "+"; instr.arg2 = instr.arg1; modified = true;
            } else if (instr.arg1 == "2" && !isConstant(instr.arg2)) {
                instr.op = "+"; instr.arg1 = instr.arg2; modified = true;
            }
        } else if (instr.op == "/") {
            if (instr.arg2 == "1" || instr.arg2 == "1.0") {
                instr.op = "="; instr.arg2 = ""; modified = true;
            }
        }

        if (modified) {
            recordTechnique("Machine-Dependent Optimization");
            recordChange("[Peephole / Strength Reduction] " + before + " --> " + instr.toString());
            changed = true;
        }
    }

    // 2. Temporary coalescing: t1 = a + b; x = t1  -->  x = a + b (if t1 used nowhere else)
    std::unordered_map<std::string, int> readCount;
    for (const TACInstruction& instr : code) {
        for (const std::string& u : getUsedOperands(instr)) {
            readCount[u]++;
        }
    }

    std::vector<TACInstruction> out1;
    for (int i = 0; i < (int)code.size(); i++) {
        if (i + 1 < (int)code.size() &&
            isPureComputationOp(code[i].op) &&
            isTempVar(code[i].result) &&
            code[i + 1].op == "=" &&
            code[i + 1].arg1 == code[i].result &&
            readCount[code[i].result] == 1) {

            TACInstruction merged = code[i];
            merged.result = code[i + 1].result;
            merged.dataType = code[i + 1].dataType != DataType::UNKNOWN
                                  ? code[i + 1].dataType
                                  : code[i].dataType;

            recordTechnique("Machine-Dependent Optimization");
            recordChange("[Peephole Coalescing] Merged temp '" + code[i].result +
                         "' directly into '" + merged.result + "'");
            out1.push_back(merged);
            i++; // Skip the redundant copy instruction
            changed = true;
        } else {
            out1.push_back(code[i]);
        }
    }

    // 3. Remove self-assignments (x = x) and redundant GOTO to the very next label
    std::vector<TACInstruction> out2;
    for (int i = 0; i < (int)out1.size(); i++) {
        if (out1[i].op == "=" && out1[i].arg1 == out1[i].result) {
            recordTechnique("Machine-Dependent Optimization");
            recordChange("[Peephole] Removed redundant self-copy: " + out1[i].toString());
            changed = true;
            continue;
        }
        if (out1[i].op == "GOTO" && i + 1 < (int)out1.size() &&
            out1[i + 1].op == "LABEL" && out1[i + 1].result == out1[i].result) {
            recordTechnique("Machine-Dependent Optimization");
            recordChange("[Peephole] Removed redundant jump to next line: " + out1[i].toString());
            changed = true;
            continue;
        }
        out2.push_back(out1[i]);
    }

    code = out2;
    return changed;
}

// ============================================================
// Main Optimization Driver
// ============================================================

OptimizationReport Optimizer::optimize(const std::vector<TACInstruction>& tac) {
    techniquesUsed.clear();
    explanations.clear();
    dagInfo = "No duplicate expressions required merging.";

    OptimizationReport report;
    report.originalTAC = tac;

    std::vector<TACInstruction> work = tac;

    // Run iterative optimization passes up to 5 rounds until no more improvements occur
    for (int pass = 0; pass < 5; pass++) {
        bool anyChange = false;
        anyChange |= runConstantFolding(work);
        anyChange |= runConstantPropagation(work);
        anyChange |= runDAGAndCSE(work);
        anyChange |= runCopyPropagation(work);
        anyChange |= runMachineDependentOptimization(work);
        anyChange |= runLoopOptimization(work);
        anyChange |= runGlobalOptimization(work);
        anyChange |= runDeadCodeElimination(work);

        if (!anyChange) {
            break;
        }
    }

    report.optimizedTAC = work;
    report.basicBlocks = buildCFG(work);
    report.appliedTechniques = techniquesUsed;
    report.changeExplanations = explanations;
    report.dagSummary = dagInfo;

    return report;
}

void Optimizer::printReport(const OptimizationReport& report, std::ostream& out) {
    out << "=== ORIGINAL TAC (" << report.originalTAC.size() << " instructions) ===\n";
    TACGenerator::printTAC(report.originalTAC, out);

    out << "\n=== OPTIMIZED TAC (" << report.optimizedTAC.size() << " instructions) ===\n";
    TACGenerator::printTAC(report.optimizedTAC, out);

    out << "\n=== OPTIMIZATION TECHNIQUES APPLIED ===\n";
    if (report.appliedTechniques.empty()) {
        out << "  (None - program was already optimal)\n";
    } else {
        for (const std::string& t : report.appliedTechniques) {
            out << "  - " << t << "\n";
        }
    }
    out << "  DAG Summary: " << report.dagSummary << "\n";

    out << "\n=== EXPLANATION OF CHANGES ===\n";
    if (report.changeExplanations.empty()) {
        out << "  No transformations were necessary.\n";
    } else {
        for (const std::string& exp : report.changeExplanations) {
            out << "  * " << exp << "\n";
        }
    }

    out << "\n";
    printCFG(report.basicBlocks, out);
}

} // namespace phoenix
