#include "intermediate/TACGenerator.h"
#include "semantic/SymbolTable.h"

namespace phoenix {

// ============================================================
// TACInstruction Formatting
// ============================================================

std::string TACInstruction::toString() const {
    if (op == "LABEL")      return result + ":";
    if (op == "GOTO")       return "    GOTO " + result;
    if (op == "IF_FALSE")   return "    IF_FALSE " + arg1 + " GOTO " + result;
    if (op == "IF_TRUE")    return "    IF_TRUE " + arg1 + " GOTO " + result;
    if (op == "FUNC_BEGIN") return "FUNC_BEGIN " + result;
    if (op == "FUNC_END")   return "FUNC_END " + result;
    if (op == "PARAM_DEF")  return "    PARAM_DEF " + result;
    if (op == "PARAM")      return "    PARAM " + arg1;
    if (op == "CALL") {
        if (result.empty()) {
            return "    CALL " + arg1 + ", " + arg2;
        }
        return "    " + result + " = CALL " + arg1 + ", " + arg2;
    }
    if (op == "RET") {
        return arg1.empty() ? "    RETURN" : ("    RETURN " + arg1);
    }
    if (op == "ALLOC")      return "    ALLOC " + result + "[" + arg1 + "]";
    if (op == "ARR_LOAD")   return "    " + result + " = " + arg1 + "[" + arg2 + "]";
    if (op == "ARR_STORE")  return "    " + result + "[" + arg1 + "] = " + arg2;
    if (op == "INPUT")      return "    INPUT " + result;
    if (op == "INPUT_ARR")  return "    INPUT " + result + "[" + arg1 + "]";
    if (op == "PRINT")      return "    PRINT " + arg1;
    if (op == "HALT")       return "    HALT";
    if (op == "NOP")        return "    NOP";
    if (op == "=")          return "    " + result + " = " + arg1;
    if (op == "UMINUS")     return "    " + result + " = -" + arg1;
    if (op == "NOT")        return "    " + result + " = NOT " + arg1;

    // Binary arithmetic, relational, and logical operations
    return "    " + result + " = " + arg1 + " " + op + " " + arg2;
}

void TACGenerator::printTAC(const std::vector<TACInstruction>& code, std::ostream& out) {
    for (const TACInstruction& instr : code) {
        out << instr.toString() << "\n";
    }
}

// ============================================================
// TACGenerator Helpers
// ============================================================

TACGenerator::TACGenerator() : tempCounter(0), labelCounter(0) {}

std::string TACGenerator::newTemp() {
    tempCounter++;
    return "t" + std::to_string(tempCounter);
}

std::string TACGenerator::newLabel(const std::string& prefix) {
    labelCounter++;
    return prefix + std::to_string(labelCounter);
}

void TACGenerator::emit(const std::string& op,
                        const std::string& arg1,
                        const std::string& arg2,
                        const std::string& result,
                        DataType type) {
    instructions.push_back({op, arg1, arg2, result, type});
}

void TACGenerator::enterScope() {
    varScopes.push_back({});
}

void TACGenerator::exitScope() {
    if (varScopes.size() > 1) {
        varScopes.pop_back();
    }
}

std::string TACGenerator::declareVar(const std::string& sourceName, DataType type) {
    // Keep the clean variable name if unused, otherwise add a numeric suffix
    std::string tacName = sourceName;
    int suffix = 2;
    while (usedVarNames.count(tacName)) {
        tacName = sourceName + "_" + std::to_string(suffix);
        suffix++;
    }
    usedVarNames.insert(tacName);
    varScopes.back()[sourceName] = tacName;
    varTypes[tacName] = type;
    return tacName;
}

std::string TACGenerator::resolveVar(const std::string& sourceName) const {
    for (int i = (int)varScopes.size() - 1; i >= 0; i--) {
        auto it = varScopes[i].find(sourceName);
        if (it != varScopes[i].end()) {
            return it->second;
        }
    }
    return sourceName;
}

DataType TACGenerator::getVarType(const std::string& tacName) const {
    auto it = varTypes.find(tacName);
    if (it != varTypes.end()) {
        return it->second;
    }
    return DataType::UNKNOWN;
}

std::string TACGenerator::defaultLiteralForType(DataType type) const {
    switch (type) {
        case DataType::NUM:   return "0";
        case DataType::FLOAT: return "0.0";
        case DataType::CHAR:  return "' '";
        case DataType::TEXT:  return "\"\"";
        case DataType::BOOL:  return "FALSE";
        default:              return "0";
    }
}

std::string TACGenerator::formatLiteral(const LiteralExpr& lit) const {
    if (lit.literalType == TokenType::TEXT_LIT) {
        return "\"" + lit.value + "\"";
    }
    if (lit.literalType == TokenType::CHAR_LIT) {
        if (lit.value == "\n") return "'\\n'";
        if (lit.value == "\t") return "'\\t'";
        if (lit.value == "\r") return "'\\r'";
        return "'" + lit.value + "'";
    }
    return lit.value;
}

// ============================================================
// Program & Function Generation
// ============================================================

std::vector<TACInstruction> TACGenerator::generate(const ProgramNode& program) {
    instructions.clear();
    varScopes.clear();
    usedVarNames.clear();
    varTypes.clear();
    breakLabels.clear();
    continueLabels.clear();
    tempCounter = 0;
    labelCounter = 0;

    // Global scope
    enterScope();

    // 1. Initialize global variables/arrays first, then jump to MAIN
    for (const auto& decl : program.globalDecls) {
        genStatement(*decl);
    }
    emit("GOTO", "", "", "MAIN");

    // 2. Generate TAC for each function definition
    for (const auto& fn : program.functions) {
        genFunction(*fn);
    }

    // 3. Generate TAC for the main program block (START Phoenix ... STOP)
    emit("LABEL", "", "", "MAIN");
    enterScope();
    for (const auto& stmt : program.mainStatements) {
        genStatement(*stmt);
    }
    exitScope();
    emit("HALT");

    return instructions;
}

void TACGenerator::genFunction(const FunctionDecl& fn) {
    std::vector<DataType> paramTypes;
    for (const Param& p : fn.params) {
        paramTypes.push_back(p.type);
    }
    std::string mangled = SymbolTable::makeMangledName(fn.name, paramTypes);

    emit("FUNC_BEGIN", "", "", mangled, fn.returnType);
    enterScope();

    // Bind incoming call arguments to parameter variables
    for (const Param& p : fn.params) {
        std::string paramTac = declareVar(p.name, p.type);
        emit("PARAM_DEF", "", "", paramTac, p.type);
    }

    if (fn.body) {
        for (const auto& stmt : fn.body->statements) {
            genStatement(*stmt);
        }
    }

    // Ensure VOID functions always end with a RET instruction
    if (fn.returnType == DataType::VOID) {
        if (instructions.empty() || instructions.back().op != "RET") {
            emit("RET");
        }
    }

    exitScope();
    emit("FUNC_END", "", "", mangled);
}

void TACGenerator::genBlock(const BlockStmt& block) {
    enterScope();
    for (const auto& stmt : block.statements) {
        genStatement(*stmt);
    }
    exitScope();
}

// ============================================================
// Statement Generation
// ============================================================

void TACGenerator::genStatement(const StmtNode& stmt) {
    if (auto* s = dynamic_cast<const VarDeclStmt*>(&stmt)) {
        genVarDecl(*s);
    } else if (auto* s = dynamic_cast<const ArrayDeclStmt*>(&stmt)) {
        genArrayDecl(*s);
    } else if (auto* s = dynamic_cast<const AssignStmt*>(&stmt)) {
        genAssign(*s);
    } else if (auto* s = dynamic_cast<const ExprStmt*>(&stmt)) {
        if (s->expr) genExpression(*s->expr);
    } else if (auto* s = dynamic_cast<const IfStmt*>(&stmt)) {
        genIf(*s);
    } else if (auto* s = dynamic_cast<const SwitchStmt*>(&stmt)) {
        genSwitch(*s);
    } else if (auto* s = dynamic_cast<const ForStmt*>(&stmt)) {
        genFor(*s);
    } else if (auto* s = dynamic_cast<const WhileStmt*>(&stmt)) {
        genWhile(*s);
    } else if (auto* s = dynamic_cast<const DoWhileStmt*>(&stmt)) {
        genDoWhile(*s);
    } else if (auto* s = dynamic_cast<const ReturnStmt*>(&stmt)) {
        genReturn(*s);
    } else if (dynamic_cast<const BreakStmt*>(&stmt)) {
        if (!breakLabels.empty()) {
            emit("GOTO", "", "", breakLabels.back());
        }
    } else if (dynamic_cast<const ContinueStmt*>(&stmt)) {
        if (!continueLabels.empty()) {
            emit("GOTO", "", "", continueLabels.back());
        }
    } else if (auto* s = dynamic_cast<const InputStmt*>(&stmt)) {
        genInput(*s);
    } else if (auto* s = dynamic_cast<const ShowStmt*>(&stmt)) {
        genShow(*s);
    } else if (auto* s = dynamic_cast<const BlockStmt*>(&stmt)) {
        genBlock(*s);
    }
}

void TACGenerator::genVarDecl(const VarDeclStmt& decl) {
    std::string tacName = declareVar(decl.name, decl.varType);
    if (decl.initializer) {
        std::string val = genExpression(*decl.initializer);
        emit("=", val, "", tacName, decl.varType);
    } else {
        emit("=", defaultLiteralForType(decl.varType), "", tacName, decl.varType);
    }
}

void TACGenerator::genArrayDecl(const ArrayDeclStmt& decl) {
    std::string tacName = declareVar(decl.name, decl.elemType);
    std::string sizeVal;
    if (decl.sizeExpr) {
        sizeVal = genExpression(*decl.sizeExpr);
    } else {
        sizeVal = std::to_string(decl.initValues.size());
    }

    emit("ALLOC", sizeVal, "", tacName, decl.elemType);

    for (int i = 0; i < (int)decl.initValues.size(); i++) {
        std::string elemVal = genExpression(*decl.initValues[i]);
        emit("ARR_STORE", std::to_string(i), elemVal, tacName, decl.elemType);
    }
}

void TACGenerator::genAssign(const AssignStmt& assign) {
    std::string target = resolveVar(assign.targetName);
    DataType t = getVarType(target);

    if (assign.indexExpr) {
        std::string idx = genExpression(*assign.indexExpr);
        std::string rhs = genExpression(*assign.value);
        if (assign.op == "=") {
            emit("ARR_STORE", idx, rhs, target, t);
        } else {
            // Compound array assignment: arr[idx] += rhs
            std::string cur = newTemp();
            emit("ARR_LOAD", target, idx, cur, t);
            std::string mathOp = assign.op.substr(0, 1); // "+", "-", "*", "/"
            std::string updated = newTemp();
            emit(mathOp, cur, rhs, updated, t);
            emit("ARR_STORE", idx, updated, target, t);
        }
        return;
    }

    std::string rhs = genExpression(*assign.value);
    if (assign.op == "=") {
        emit("=", rhs, "", target, t);
    } else {
        std::string mathOp = assign.op.substr(0, 1);
        std::string updated = newTemp();
        emit(mathOp, target, rhs, updated, t);
        emit("=", updated, "", target, t);
    }
}

void TACGenerator::genIf(const IfStmt& ifStmt) {
    std::string cond = genExpression(*ifStmt.condition);

    if (!ifStmt.elseBranch) {
        std::string endLabel = newLabel("L_ifend");
        emit("IF_FALSE", cond, "", endLabel);
        if (ifStmt.thenBlock) {
            genBlock(*ifStmt.thenBlock);
        }
        emit("LABEL", "", "", endLabel);
        return;
    }

    std::string elseLabel = newLabel("L_else");
    std::string endLabel = newLabel("L_ifend");

    emit("IF_FALSE", cond, "", elseLabel);
    if (ifStmt.thenBlock) {
        genBlock(*ifStmt.thenBlock);
    }
    emit("GOTO", "", "", endLabel);

    emit("LABEL", "", "", elseLabel);
    if (auto* nestedIf = dynamic_cast<const IfStmt*>(ifStmt.elseBranch.get())) {
        genIf(*nestedIf);
    } else if (auto* elseBlk = dynamic_cast<const BlockStmt*>(ifStmt.elseBranch.get())) {
        genBlock(*elseBlk);
    }
    emit("LABEL", "", "", endLabel);
}

void TACGenerator::genSwitch(const SwitchStmt& sw) {
    std::string swVal = genExpression(*sw.expr);
    std::string endLabel = newLabel("L_swend");
    std::string defaultLabel = "";

    std::vector<std::string> caseLabels(sw.cases.size());
    for (int i = 0; i < (int)sw.cases.size(); i++) {
        if (sw.cases[i].isDefault) {
            caseLabels[i] = newLabel("L_default");
            defaultLabel = caseLabels[i];
        } else {
            caseLabels[i] = newLabel("L_case");
        }
    }

    // Dispatch table: compare switch expression against each CASE constant
    for (int i = 0; i < (int)sw.cases.size(); i++) {
        if (!sw.cases[i].isDefault && sw.cases[i].caseValue) {
            std::string cVal = genExpression(*sw.cases[i].caseValue);
            std::string cmpTemp = newTemp();
            emit("==", swVal, cVal, cmpTemp, DataType::BOOL);
            emit("IF_TRUE", cmpTemp, "", caseLabels[i]);
        }
    }

    if (!defaultLabel.empty()) {
        emit("GOTO", "", "", defaultLabel);
    } else {
        emit("GOTO", "", "", endLabel);
    }

    // Emit each case body; BREAK inside jumps to endLabel
    breakLabels.push_back(endLabel);
    enterScope();
    for (int i = 0; i < (int)sw.cases.size(); i++) {
        emit("LABEL", "", "", caseLabels[i]);
        for (const auto& stmt : sw.cases[i].statements) {
            genStatement(*stmt);
        }
    }
    exitScope();
    breakLabels.pop_back();

    emit("LABEL", "", "", endLabel);
}

void TACGenerator::genFor(const ForStmt& forStmt) {
    enterScope();

    if (forStmt.init) {
        genStatement(*forStmt.init);
    }

    std::string condLabel = newLabel("L_for_cond");
    std::string updateLabel = newLabel("L_for_upd");
    std::string endLabel = newLabel("L_for_end");

    emit("LABEL", "", "", condLabel);
    if (forStmt.condition) {
        std::string cond = genExpression(*forStmt.condition);
        emit("IF_FALSE", cond, "", endLabel);
    }

    breakLabels.push_back(endLabel);
    continueLabels.push_back(updateLabel);
    if (forStmt.body) {
        // Use body statements inside the FOR scope so the loop variable stays visible
        for (const auto& stmt : forStmt.body->statements) {
            genStatement(*stmt);
        }
    }
    continueLabels.pop_back();
    breakLabels.pop_back();

    emit("LABEL", "", "", updateLabel);
    if (forStmt.update) {
        genStatement(*forStmt.update);
    }
    emit("GOTO", "", "", condLabel);

    emit("LABEL", "", "", endLabel);
    exitScope();
}

void TACGenerator::genWhile(const WhileStmt& whileStmt) {
    std::string startLabel = newLabel("L_while");
    std::string endLabel = newLabel("L_wend");

    emit("LABEL", "", "", startLabel);
    std::string cond = genExpression(*whileStmt.condition);
    emit("IF_FALSE", cond, "", endLabel);

    breakLabels.push_back(endLabel);
    continueLabels.push_back(startLabel);
    if (whileStmt.body) {
        genBlock(*whileStmt.body);
    }
    continueLabels.pop_back();
    breakLabels.pop_back();

    emit("GOTO", "", "", startLabel);
    emit("LABEL", "", "", endLabel);
}

void TACGenerator::genDoWhile(const DoWhileStmt& doStmt) {
    std::string startLabel = newLabel("L_do");
    std::string condLabel = newLabel("L_do_cond");
    std::string endLabel = newLabel("L_do_end");

    emit("LABEL", "", "", startLabel);

    breakLabels.push_back(endLabel);
    continueLabels.push_back(condLabel);
    if (doStmt.body) {
        genBlock(*doStmt.body);
    }
    continueLabels.pop_back();
    breakLabels.pop_back();

    emit("LABEL", "", "", condLabel);
    std::string cond = genExpression(*doStmt.condition);
    emit("IF_TRUE", cond, "", startLabel);
    emit("LABEL", "", "", endLabel);
}

void TACGenerator::genReturn(const ReturnStmt& ret) {
    if (ret.value) {
        std::string val = genExpression(*ret.value);
        emit("RET", val);
    } else {
        emit("RET");
    }
}

void TACGenerator::genInput(const InputStmt& in) {
    std::string target = resolveVar(in.targetName);
    DataType t = getVarType(target);
    if (in.indexExpr) {
        std::string idx = genExpression(*in.indexExpr);
        emit("INPUT_ARR", idx, "", target, t);
    } else {
        emit("INPUT", "", "", target, t);
    }
}

void TACGenerator::genShow(const ShowStmt& show) {
    if (show.expr) {
        std::string val = genExpression(*show.expr);
        emit("PRINT", val, "", "", show.expr->inferredType);
    }
}

// ============================================================
// Expression Generation
// ============================================================

std::string TACGenerator::genExpression(const ExprNode& expr) {
    if (auto* lit = dynamic_cast<const LiteralExpr*>(&expr)) {
        return formatLiteral(*lit);
    }
    if (auto* var = dynamic_cast<const VarExpr*>(&expr)) {
        return resolveVar(var->name);
    }
    if (auto* arr = dynamic_cast<const ArrayAccessExpr*>(&expr)) {
        std::string arrName = resolveVar(arr->name);
        std::string idx = genExpression(*arr->index);
        std::string temp = newTemp();
        emit("ARR_LOAD", arrName, idx, temp, getVarType(arrName));
        return temp;
    }
    if (auto* un = dynamic_cast<const UnaryExpr*>(&expr)) {
        std::string operand = genExpression(*un->operand);
        if (un->op == "+") {
            return operand;
        }
        std::string temp = newTemp();
        std::string opName = (un->op == "-") ? "UMINUS" : un->op;
        emit(opName, operand, "", temp, un->inferredType);
        return temp;
    }
    if (auto* bin = dynamic_cast<const BinaryExpr*>(&expr)) {
        std::string left = genExpression(*bin->left);
        std::string right = genExpression(*bin->right);
        std::string temp = newTemp();
        emit(bin->op, left, right, temp, bin->inferredType);
        return temp;
    }
    if (auto* call = dynamic_cast<const CallExpr*>(&expr)) {
        // Evaluate all argument expressions first so nested calls do not mix PARAMs
        std::vector<std::string> argVals;
        for (const auto& arg : call->args) {
            argVals.push_back(genExpression(*arg));
        }
        for (const std::string& val : argVals) {
            emit("PARAM", val);
        }

        std::string targetFunc = call->resolvedName.empty() ? call->funcName : call->resolvedName;
        std::string resultTemp = (call->inferredType == DataType::VOID) ? "" : newTemp();
        emit("CALL", targetFunc, std::to_string(argVals.size()), resultTemp, call->inferredType);
        return resultTemp;
    }

    return "";
}

} // namespace phoenix
