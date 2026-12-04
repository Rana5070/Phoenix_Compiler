#include "semantic/SemanticAnalyzer.h"

#include <unordered_set>

namespace phoenix {

SemanticAnalyzer::SemanticAnalyzer()
    : insideFunction(false),
      currentReturnType(DataType::VOID),
      loopDepth(0),
      switchDepth(0) {}

void SemanticAnalyzer::reportError(const std::string& msg, int line, int col) {
    errors.push_back({msg, line, col});
}

// ============================================================
// Type Equivalence & Implicit Conversion Helpers
// ============================================================

bool SemanticAnalyzer::isNumeric(DataType t) const {
    return t == DataType::NUM || t == DataType::FLOAT;
}

bool SemanticAnalyzer::areEquivalent(DataType a, DataType b) const {
    return a == b && a != DataType::UNKNOWN;
}

bool SemanticAnalyzer::canAssign(DataType target, DataType source) const {
    if (target == DataType::UNKNOWN || source == DataType::UNKNOWN) {
        return true; // Avoid cascading errors after an earlier error
    }
    if (target == source) {
        return true;
    }
    // Widening conversion: NUM can be assigned to FLOAT safely
    if (target == DataType::FLOAT && source == DataType::NUM) {
        return true;
    }
    return false;
}

DataType SemanticAnalyzer::widerNumericType(DataType a, DataType b) const {
    if (a == DataType::FLOAT || b == DataType::FLOAT) {
        return DataType::FLOAT;
    }
    return DataType::NUM;
}

bool SemanticAnalyzer::evalConstInt(const ExprNode* expr, int& outValue) const {
    if (!expr) return false;

    if (auto* lit = dynamic_cast<const LiteralExpr*>(expr)) {
        if (lit->literalType == TokenType::NUM_LIT) {
            outValue = std::stoi(lit->value);
            return true;
        }
        return false;
    }
    if (auto* un = dynamic_cast<const UnaryExpr*>(expr)) {
        int val = 0;
        if (!evalConstInt(un->operand.get(), val)) return false;
        if (un->op == "-") { outValue = -val; return true; }
        if (un->op == "+") { outValue = val; return true; }
        return false;
    }
    if (auto* bin = dynamic_cast<const BinaryExpr*>(expr)) {
        int l = 0, r = 0;
        if (!evalConstInt(bin->left.get(), l) || !evalConstInt(bin->right.get(), r)) {
            return false;
        }
        if (bin->op == "+") { outValue = l + r; return true; }
        if (bin->op == "-") { outValue = l - r; return true; }
        if (bin->op == "*") { outValue = l * r; return true; }
        if (bin->op == "/" && r != 0) { outValue = l / r; return true; }
        if (bin->op == "%" && r != 0) { outValue = l % r; return true; }
    }
    return false;
}

bool SemanticAnalyzer::hasGuaranteedReturn(const StmtNode* stmt) const {
    if (!stmt) return false;
    if (dynamic_cast<const ReturnStmt*>(stmt)) {
        return true;
    }
    if (auto* blk = dynamic_cast<const BlockStmt*>(stmt)) {
        for (const auto& s : blk->statements) {
            if (hasGuaranteedReturn(s.get())) {
                return true;
            }
        }
        return false;
    }
    if (auto* ifStmt = dynamic_cast<const IfStmt*>(stmt)) {
        if (!ifStmt->elseBranch) return false;
        return hasGuaranteedReturn(ifStmt->thenBlock.get()) &&
               hasGuaranteedReturn(ifStmt->elseBranch.get());
    }
    return false;
}

void SemanticAnalyzer::printErrors(const std::vector<SemanticError>& errors, std::ostream& out) {
    for (const SemanticError& err : errors) {
        out << "Semantic Error:\n"
            << err.message << "\n\n"
            << "Line: " << err.line << "\n"
            << "Column: " << err.column << "\n\n";
    }
}

// ============================================================
// Program Entry & Function Registration
// ============================================================

void SemanticAnalyzer::analyze(ProgramNode& program) {
    symbolTable.clear();
    errors.clear();
    insideFunction = false;
    currentReturnType = DataType::VOID;
    loopDepth = 0;
    switchDepth = 0;

    // 1. Analyze global variables/arrays first so functions can access them
    for (auto& decl : program.globalDecls) {
        analyzeStatement(*decl);
    }

    // 2. Register all function signatures first (allows recursion and mutual calls)
    for (auto& fn : program.functions) {
        registerFunction(*fn);
    }

    // 3. Analyze each function body
    for (auto& fn : program.functions) {
        analyzeFunction(*fn);
    }

    // 4. Analyze the main program statements inside START Phoenix ... STOP
    symbolTable.enterScope("main");
    for (auto& stmt : program.mainStatements) {
        analyzeStatement(*stmt);
    }
    symbolTable.exitScope();
}

void SemanticAnalyzer::registerFunction(FunctionDecl& fn) {
    std::vector<DataType> paramTypes;
    for (const Param& p : fn.params) {
        paramTypes.push_back(p.type);
    }

    FunctionSymbol sym;
    sym.name = fn.name;
    sym.returnType = fn.returnType;
    sym.paramTypes = paramTypes;
    sym.mangledName = SymbolTable::makeMangledName(fn.name, paramTypes);
    sym.line = fn.line;
    sym.column = fn.column;

    if (!symbolTable.declareFunction(sym)) {
        reportError("Function '" + fn.name + "' with identical parameter types is already declared",
                    fn.line, fn.column);
    }
}

void SemanticAnalyzer::analyzeFunction(FunctionDecl& fn) {
    insideFunction = true;
    currentReturnType = fn.returnType;

    symbolTable.enterScope("func:" + fn.name);

    // Declare parameters in the function's local scope
    for (const Param& p : fn.params) {
        Symbol paramSym;
        paramSym.name = p.name;
        paramSym.type = p.type;
        paramSym.isArray = false;
        paramSym.arraySize = 0;
        paramSym.line = p.line;
        paramSym.column = p.column;

        if (!symbolTable.declareSymbol(paramSym)) {
            reportError("Duplicate parameter name '" + p.name + "' in function '" + fn.name + "'",
                        p.line, p.column);
        }
    }

    if (fn.body) {
        for (auto& stmt : fn.body->statements) {
            analyzeStatement(*stmt);
        }
    }

    // Ensure non-VOID functions always return a value
    if (fn.returnType != DataType::VOID && !hasGuaranteedReturn(fn.body.get())) {
        reportError("Non-VOID function '" + fn.name + "' must return a value on all paths",
                    fn.line, fn.column);
    }

    symbolTable.exitScope();
    insideFunction = false;
    currentReturnType = DataType::VOID;
}

void SemanticAnalyzer::analyzeBlock(BlockStmt& block, const std::string& scopeName) {
    symbolTable.enterScope(scopeName);
    for (auto& stmt : block.statements) {
        analyzeStatement(*stmt);
    }
    symbolTable.exitScope();
}

// ============================================================
// Statement Analysis
// ============================================================

void SemanticAnalyzer::analyzeStatement(StmtNode& stmt) {
    if (auto* s = dynamic_cast<VarDeclStmt*>(&stmt)) {
        analyzeVarDecl(*s);
    } else if (auto* s = dynamic_cast<ArrayDeclStmt*>(&stmt)) {
        analyzeArrayDecl(*s);
    } else if (auto* s = dynamic_cast<AssignStmt*>(&stmt)) {
        analyzeAssign(*s);
    } else if (auto* s = dynamic_cast<ExprStmt*>(&stmt)) {
        if (s->expr) {
            analyzeExpression(*s->expr);
        }
    } else if (auto* s = dynamic_cast<IfStmt*>(&stmt)) {
        analyzeIf(*s);
    } else if (auto* s = dynamic_cast<SwitchStmt*>(&stmt)) {
        analyzeSwitch(*s);
    } else if (auto* s = dynamic_cast<ForStmt*>(&stmt)) {
        analyzeFor(*s);
    } else if (auto* s = dynamic_cast<WhileStmt*>(&stmt)) {
        analyzeWhile(*s);
    } else if (auto* s = dynamic_cast<DoWhileStmt*>(&stmt)) {
        analyzeDoWhile(*s);
    } else if (auto* s = dynamic_cast<ReturnStmt*>(&stmt)) {
        analyzeReturn(*s);
    } else if (auto* s = dynamic_cast<BreakStmt*>(&stmt)) {
        if (loopDepth == 0 && switchDepth == 0) {
            reportError("'BREAK' can only be used inside a loop or SWITCH", s->line, s->column);
        }
    } else if (auto* s = dynamic_cast<ContinueStmt*>(&stmt)) {
        if (loopDepth == 0) {
            reportError("'CONTINUE' can only be used inside a loop", s->line, s->column);
        }
    } else if (auto* s = dynamic_cast<InputStmt*>(&stmt)) {
        analyzeInput(*s);
    } else if (auto* s = dynamic_cast<ShowStmt*>(&stmt)) {
        analyzeShow(*s);
    } else if (auto* s = dynamic_cast<BlockStmt*>(&stmt)) {
        analyzeBlock(*s, "block");
    }
}

void SemanticAnalyzer::analyzeVarDecl(VarDeclStmt& decl) {
    // Analyze the initializer expression before declaring, or check type match
    DataType initType = DataType::UNKNOWN;
    if (decl.initializer) {
        initType = analyzeExpression(*decl.initializer);
        if (!canAssign(decl.varType, initType)) {
            reportError("Cannot initialize " + dataTypeToString(decl.varType) + " variable '" +
                        decl.name + "' with value of type " + dataTypeToString(initType),
                        decl.line, decl.column);
        }
    }

    Symbol sym;
    sym.name = decl.name;
    sym.type = decl.varType;
    sym.isArray = false;
    sym.arraySize = 0;
    sym.line = decl.line;
    sym.column = decl.column;

    if (!symbolTable.declareSymbol(sym)) {
        reportError("Variable '" + decl.name + "' is already declared in this scope",
                    decl.line, decl.column);
    }
}

void SemanticAnalyzer::analyzeArrayDecl(ArrayDeclStmt& decl) {
    int sizeVal = -1;

    if (decl.sizeExpr) {
        DataType szType = analyzeExpression(*decl.sizeExpr);
        if (szType != DataType::NUM && szType != DataType::UNKNOWN) {
            reportError("Array size for '" + decl.name + "' must be of type NUM",
                        decl.sizeExpr->line, decl.sizeExpr->column);
        }
        if (evalConstInt(decl.sizeExpr.get(), sizeVal)) {
            if (sizeVal <= 0) {
                reportError("Array size for '" + decl.name + "' must be greater than 0",
                            decl.sizeExpr->line, decl.sizeExpr->column);
            }
        }
    } else {
        // ARRAY TYPE name[] = { ... } gets its size from the initializer list
        sizeVal = (int)decl.initValues.size();
    }

    if (!decl.initValues.empty() && sizeVal > 0 && (int)decl.initValues.size() > sizeVal) {
        reportError("Too many initializers for array '" + decl.name + "' (size " +
                    std::to_string(sizeVal) + ")", decl.line, decl.column);
    }

    for (auto& val : decl.initValues) {
        DataType valType = analyzeExpression(*val);
        if (!canAssign(decl.elemType, valType)) {
            reportError("Array initializer of type " + dataTypeToString(valType) +
                        " does not match array element type " + dataTypeToString(decl.elemType),
                        val->line, val->column);
        }
    }

    Symbol sym;
    sym.name = decl.name;
    sym.type = decl.elemType;
    sym.isArray = true;
    sym.arraySize = sizeVal;
    sym.line = decl.line;
    sym.column = decl.column;

    if (!symbolTable.declareSymbol(sym)) {
        reportError("Array '" + decl.name + "' is already declared in this scope",
                    decl.line, decl.column);
    }
}

void SemanticAnalyzer::analyzeAssign(AssignStmt& assign) {
    Symbol* sym = symbolTable.lookupSymbol(assign.targetName);
    if (!sym) {
        reportError("Variable '" + assign.targetName + "' has not been declared",
                    assign.line, assign.column);
        if (assign.indexExpr) analyzeExpression(*assign.indexExpr);
        if (assign.value) analyzeExpression(*assign.value);
        return;
    }

    // Validate array indexing vs normal variable assignment
    if (assign.indexExpr) {
        if (!sym->isArray) {
            reportError("'" + assign.targetName + "' is not an array and cannot be indexed",
                        assign.line, assign.column);
        }
        DataType idxType = analyzeExpression(*assign.indexExpr);
        if (idxType != DataType::NUM && idxType != DataType::UNKNOWN) {
            reportError("Array index for '" + assign.targetName + "' must be of type NUM",
                        assign.indexExpr->line, assign.indexExpr->column);
        }
        int constIdx = 0;
        if (sym->isArray && sym->arraySize > 0 && evalConstInt(assign.indexExpr.get(), constIdx)) {
            if (constIdx < 0 || constIdx >= sym->arraySize) {
                reportError("Array index " + std::to_string(constIdx) + " out of bounds for '" +
                            assign.targetName + "' (size " + std::to_string(sym->arraySize) + ")",
                            assign.indexExpr->line, assign.indexExpr->column);
            }
        }
    } else if (sym->isArray) {
        reportError("Array '" + assign.targetName + "' cannot be assigned without an index",
                    assign.line, assign.column);
    }

    DataType rhsType = analyzeExpression(*assign.value);
    if (rhsType == DataType::UNKNOWN) {
        return;
    }

    if (assign.op == "=") {
        if (!canAssign(sym->type, rhsType)) {
            reportError("Cannot assign value of type " + dataTypeToString(rhsType) +
                        " to " + dataTypeToString(sym->type) + " '" + assign.targetName + "'",
                        assign.line, assign.column);
        }
    } else if (assign.op == "+=") {
        bool validText = (sym->type == DataType::TEXT && rhsType == DataType::TEXT);
        bool validNum = (isNumeric(sym->type) && isNumeric(rhsType) && canAssign(sym->type, rhsType));
        if (!validText && !validNum) {
            reportError("Invalid '+=' between " + dataTypeToString(sym->type) +
                        " and " + dataTypeToString(rhsType), assign.line, assign.column);
        }
    } else {
        // -=, *=, /=
        if (!isNumeric(sym->type) || !isNumeric(rhsType) || !canAssign(sym->type, rhsType)) {
            reportError("Operator '" + assign.op + "' requires compatible numeric types, got " +
                        dataTypeToString(sym->type) + " and " + dataTypeToString(rhsType),
                        assign.line, assign.column);
        }
    }
}

void SemanticAnalyzer::analyzeIf(IfStmt& ifStmt) {
    DataType condType = analyzeExpression(*ifStmt.condition);
    if (condType != DataType::BOOL && condType != DataType::UNKNOWN) {
        reportError("IF condition must evaluate to BOOL, got " + dataTypeToString(condType),
                    ifStmt.condition->line, ifStmt.condition->column);
    }

    if (ifStmt.thenBlock) {
        analyzeBlock(*ifStmt.thenBlock, "if");
    }
    if (ifStmt.elseBranch) {
        if (auto* nestedIf = dynamic_cast<IfStmt*>(ifStmt.elseBranch.get())) {
            analyzeIf(*nestedIf);
        } else if (auto* elseBlk = dynamic_cast<BlockStmt*>(ifStmt.elseBranch.get())) {
            analyzeBlock(*elseBlk, "else");
        }
    }
}

void SemanticAnalyzer::analyzeSwitch(SwitchStmt& sw) {
    DataType swType = analyzeExpression(*sw.expr);
    if (swType != DataType::NUM && swType != DataType::CHAR &&
        swType != DataType::TEXT && swType != DataType::BOOL && swType != DataType::UNKNOWN) {
        reportError("SWITCH expression cannot have type " + dataTypeToString(swType),
                    sw.expr->line, sw.expr->column);
    }

    switchDepth++;
    symbolTable.enterScope("switch");

    std::unordered_set<std::string> seenCases;
    for (SwitchCase& c : sw.cases) {
        if (!c.isDefault && c.caseValue) {
            DataType caseType = analyzeExpression(*c.caseValue);
            if (swType != DataType::UNKNOWN && caseType != DataType::UNKNOWN &&
                !areEquivalent(swType, caseType)) {
                reportError("CASE type " + dataTypeToString(caseType) +
                            " does not match SWITCH type " + dataTypeToString(swType),
                            c.line, c.column);
            }

            // Detect duplicate CASE values
            std::string key;
            if (auto* lit = dynamic_cast<LiteralExpr*>(c.caseValue.get())) {
                key = lit->value;
            } else if (auto* un = dynamic_cast<UnaryExpr*>(c.caseValue.get())) {
                if (auto* innerLit = dynamic_cast<LiteralExpr*>(un->operand.get())) {
                    key = un->op + innerLit->value;
                }
            }
            if (!key.empty()) {
                if (seenCases.count(key)) {
                    reportError("Duplicate CASE label '" + key + "' in SWITCH", c.line, c.column);
                }
                seenCases.insert(key);
            }
        }

        for (auto& stmt : c.statements) {
            analyzeStatement(*stmt);
        }
    }

    symbolTable.exitScope();
    switchDepth--;
}

void SemanticAnalyzer::analyzeFor(ForStmt& forStmt) {
    // Enter loop scope before init so loop variable (e.g. NUM i = 0) belongs to the FOR scope
    symbolTable.enterScope("for");

    if (forStmt.init) {
        analyzeStatement(*forStmt.init);
    }
    if (forStmt.condition) {
        DataType condType = analyzeExpression(*forStmt.condition);
        if (condType != DataType::BOOL && condType != DataType::UNKNOWN) {
            reportError("FOR condition must evaluate to BOOL, got " + dataTypeToString(condType),
                        forStmt.condition->line, forStmt.condition->column);
        }
    }
    if (forStmt.update) {
        analyzeStatement(*forStmt.update);
    }

    loopDepth++;
    if (forStmt.body) {
        for (auto& stmt : forStmt.body->statements) {
            analyzeStatement(*stmt);
        }
    }
    loopDepth--;

    symbolTable.exitScope();
}

void SemanticAnalyzer::analyzeWhile(WhileStmt& whileStmt) {
    DataType condType = analyzeExpression(*whileStmt.condition);
    if (condType != DataType::BOOL && condType != DataType::UNKNOWN) {
        reportError("WHILE condition must evaluate to BOOL, got " + dataTypeToString(condType),
                    whileStmt.condition->line, whileStmt.condition->column);
    }

    loopDepth++;
    if (whileStmt.body) {
        analyzeBlock(*whileStmt.body, "while");
    }
    loopDepth--;
}

void SemanticAnalyzer::analyzeDoWhile(DoWhileStmt& doStmt) {
    loopDepth++;
    if (doStmt.body) {
        analyzeBlock(*doStmt.body, "do_while");
    }
    loopDepth--;

    DataType condType = analyzeExpression(*doStmt.condition);
    if (condType != DataType::BOOL && condType != DataType::UNKNOWN) {
        reportError("DO-WHILE condition must evaluate to BOOL, got " + dataTypeToString(condType),
                    doStmt.condition->line, doStmt.condition->column);
    }
}

void SemanticAnalyzer::analyzeReturn(ReturnStmt& ret) {
    if (!insideFunction) {
        reportError("'RETURN' can only be used inside a FUNCTION", ret.line, ret.column);
        if (ret.value) analyzeExpression(*ret.value);
        return;
    }

    if (currentReturnType == DataType::VOID) {
        if (ret.value) {
            analyzeExpression(*ret.value);
            reportError("VOID function cannot return a value", ret.line, ret.column);
        }
        return;
    }

    if (!ret.value) {
        reportError("Non-VOID function must return a value of type " +
                    dataTypeToString(currentReturnType), ret.line, ret.column);
        return;
    }

    DataType valType = analyzeExpression(*ret.value);
    if (!canAssign(currentReturnType, valType)) {
        reportError("Return type mismatch: expected " + dataTypeToString(currentReturnType) +
                    ", got " + dataTypeToString(valType), ret.line, ret.column);
    }
}

void SemanticAnalyzer::analyzeInput(InputStmt& in) {
    Symbol* sym = symbolTable.lookupSymbol(in.targetName);
    if (!sym) {
        reportError("Variable '" + in.targetName + "' has not been declared", in.line, in.column);
        if (in.indexExpr) analyzeExpression(*in.indexExpr);
        return;
    }

    if (in.indexExpr) {
        if (!sym->isArray) {
            reportError("'" + in.targetName + "' is not an array and cannot be indexed",
                        in.line, in.column);
        }
        DataType idxType = analyzeExpression(*in.indexExpr);
        if (idxType != DataType::NUM && idxType != DataType::UNKNOWN) {
            reportError("Array index in INPUT must be of type NUM",
                        in.indexExpr->line, in.indexExpr->column);
        }
        int constIdx = 0;
        if (sym->isArray && sym->arraySize > 0 && evalConstInt(in.indexExpr.get(), constIdx)) {
            if (constIdx < 0 || constIdx >= sym->arraySize) {
                reportError("Array index " + std::to_string(constIdx) + " out of bounds for '" +
                            in.targetName + "'", in.indexExpr->line, in.indexExpr->column);
            }
        }
    } else if (sym->isArray) {
        reportError("Cannot read directly into whole array '" + in.targetName + "'; provide an index",
                    in.line, in.column);
    }
}

void SemanticAnalyzer::analyzeShow(ShowStmt& show) {
    if (show.expr) {
        DataType t = analyzeExpression(*show.expr);
        if (t == DataType::VOID) {
            reportError("Cannot pass a VOID expression to SHOW", show.line, show.column);
        }
    }
}

// ============================================================
// Expression Analysis (Bottom-Up Type Synthesis)
// ============================================================

DataType SemanticAnalyzer::analyzeExpression(ExprNode& expr) {
    DataType result = DataType::UNKNOWN;

    if (auto* lit = dynamic_cast<LiteralExpr*>(&expr)) {
        result = analyzeLiteral(*lit);
    } else if (auto* var = dynamic_cast<VarExpr*>(&expr)) {
        result = analyzeVar(*var);
    } else if (auto* arr = dynamic_cast<ArrayAccessExpr*>(&expr)) {
        result = analyzeArrayAccess(*arr);
    } else if (auto* un = dynamic_cast<UnaryExpr*>(&expr)) {
        result = analyzeUnary(*un);
    } else if (auto* bin = dynamic_cast<BinaryExpr*>(&expr)) {
        result = analyzeBinary(*bin);
    } else if (auto* call = dynamic_cast<CallExpr*>(&expr)) {
        result = analyzeCall(*call);
    }

    expr.inferredType = result;
    return result;
}

DataType SemanticAnalyzer::analyzeLiteral(LiteralExpr& lit) {
    switch (lit.literalType) {
        case TokenType::NUM_LIT:   return DataType::NUM;
        case TokenType::FLOAT_LIT: return DataType::FLOAT;
        case TokenType::CHAR_LIT:  return DataType::CHAR;
        case TokenType::TEXT_LIT:  return DataType::TEXT;
        case TokenType::KW_TRUE:
        case TokenType::KW_FALSE:  return DataType::BOOL;
        default:                   return DataType::UNKNOWN;
    }
}

DataType SemanticAnalyzer::analyzeVar(VarExpr& var) {
    Symbol* sym = symbolTable.lookupSymbol(var.name);
    if (!sym) {
        reportError("Variable '" + var.name + "' has not been declared", var.line, var.column);
        return DataType::UNKNOWN;
    }
    if (sym->isArray) {
        reportError("Array '" + var.name + "' must be indexed with '[index]'", var.line, var.column);
        return DataType::UNKNOWN;
    }
    return sym->type;
}

DataType SemanticAnalyzer::analyzeArrayAccess(ArrayAccessExpr& access) {
    Symbol* sym = symbolTable.lookupSymbol(access.name);
    if (!sym) {
        reportError("Array '" + access.name + "' has not been declared", access.line, access.column);
        if (access.index) analyzeExpression(*access.index);
        return DataType::UNKNOWN;
    }
    if (!sym->isArray) {
        reportError("'" + access.name + "' is not an array", access.line, access.column);
        if (access.index) analyzeExpression(*access.index);
        return DataType::UNKNOWN;
    }

    DataType idxType = analyzeExpression(*access.index);
    if (idxType != DataType::NUM && idxType != DataType::UNKNOWN) {
        reportError("Array index must be of type NUM, got " + dataTypeToString(idxType),
                    access.index->line, access.index->column);
    }

    int constIdx = 0;
    if (sym->arraySize > 0 && evalConstInt(access.index.get(), constIdx)) {
        if (constIdx < 0 || constIdx >= sym->arraySize) {
            reportError("Array index " + std::to_string(constIdx) + " out of bounds for '" +
                        access.name + "' (size " + std::to_string(sym->arraySize) + ")",
                        access.index->line, access.index->column);
        }
    }
    return sym->type;
}

DataType SemanticAnalyzer::analyzeUnary(UnaryExpr& unary) {
    DataType opType = analyzeExpression(*unary.operand);
    if (opType == DataType::UNKNOWN) {
        return DataType::UNKNOWN;
    }

    if (unary.op == "NOT") {
        if (opType != DataType::BOOL) {
            reportError("'NOT' requires a BOOL operand, got " + dataTypeToString(opType),
                        unary.line, unary.column);
            return DataType::UNKNOWN;
        }
        return DataType::BOOL;
    }

    // Unary '+' or '-'
    if (!isNumeric(opType)) {
        reportError("Unary '" + unary.op + "' requires a numeric operand, got " +
                    dataTypeToString(opType), unary.line, unary.column);
        return DataType::UNKNOWN;
    }
    return opType;
}

DataType SemanticAnalyzer::analyzeBinary(BinaryExpr& bin) {
    DataType leftType = analyzeExpression(*bin.left);
    DataType rightType = analyzeExpression(*bin.right);

    if (leftType == DataType::UNKNOWN || rightType == DataType::UNKNOWN) {
        return DataType::UNKNOWN;
    }

    const std::string& op = bin.op;

    // Logical operators
    if (op == "AND" || op == "OR") {
        if (leftType != DataType::BOOL || rightType != DataType::BOOL) {
            reportError("Logical '" + op + "' requires BOOL operands, got " +
                        dataTypeToString(leftType) + " and " + dataTypeToString(rightType),
                        bin.line, bin.column);
            return DataType::UNKNOWN;
        }
        return DataType::BOOL;
    }

    // Equality operators work across matching types or mixed NUM/FLOAT
    if (op == "==" || op == "!=") {
        if (areEquivalent(leftType, rightType) || (isNumeric(leftType) && isNumeric(rightType))) {
            return DataType::BOOL;
        }
        reportError("Cannot compare " + dataTypeToString(leftType) + " and " +
                    dataTypeToString(rightType) + " with '" + op + "'",
                    bin.line, bin.column);
        return DataType::UNKNOWN;
    }

    // Ordering operators (<, >, <=, >=)
    if (op == "<" || op == ">" || op == "<=" || op == ">=") {
        if ((isNumeric(leftType) && isNumeric(rightType)) ||
            (leftType == DataType::CHAR && rightType == DataType::CHAR)) {
            return DataType::BOOL;
        }
        reportError("Operator '" + op + "' cannot compare " + dataTypeToString(leftType) +
                    " and " + dataTypeToString(rightType), bin.line, bin.column);
        return DataType::UNKNOWN;
    }

    // Modulo requires two NUMs
    if (op == "%") {
        if (leftType == DataType::NUM && rightType == DataType::NUM) {
            return DataType::NUM;
        }
        reportError("Operator '%' requires two NUM operands, got " +
                    dataTypeToString(leftType) + " and " + dataTypeToString(rightType),
                    bin.line, bin.column);
        return DataType::UNKNOWN;
    }

    // '+' is overloaded for numeric addition and TEXT concatenation
    if (op == "+") {
        if (leftType == DataType::TEXT && rightType == DataType::TEXT) {
            return DataType::TEXT;
        }
        if (isNumeric(leftType) && isNumeric(rightType)) {
            return widerNumericType(leftType, rightType);
        }
        reportError("Invalid operands for '+': " + dataTypeToString(leftType) +
                    " and " + dataTypeToString(rightType), bin.line, bin.column);
        return DataType::UNKNOWN;
    }

    // '-', '*', '/' work on NUM and FLOAT
    if (op == "-" || op == "*" || op == "/") {
        if (isNumeric(leftType) && isNumeric(rightType)) {
            return widerNumericType(leftType, rightType);
        }
        reportError("Operator '" + op + "' requires numeric operands, got " +
                    dataTypeToString(leftType) + " and " + dataTypeToString(rightType),
                    bin.line, bin.column);
        return DataType::UNKNOWN;
    }

    return DataType::UNKNOWN;
}

DataType SemanticAnalyzer::analyzeCall(CallExpr& call) {
    // Evaluate all argument types first
    std::vector<DataType> argTypes;
    for (auto& arg : call.args) {
        DataType t = analyzeExpression(*arg);
        if (t == DataType::UNKNOWN) {
            return DataType::UNKNOWN;
        }
        argTypes.push_back(t);
    }

    std::vector<FunctionSymbol> candidates = symbolTable.getOverloads(call.funcName);
    if (candidates.empty()) {
        reportError("Function '" + call.funcName + "' has not been declared",
                    call.line, call.column);
        return DataType::UNKNOWN;
    }

    // Step 1: Try to find an exact parameter match first
    for (const FunctionSymbol& fn : candidates) {
        if (fn.paramTypes == argTypes) {
            call.resolvedName = fn.mangledName;
            return fn.returnType;
        }
    }

    // Step 2: Otherwise look for a match using NUM -> FLOAT widening
    std::vector<FunctionSymbol> compatible;
    for (const FunctionSymbol& fn : candidates) {
        if (fn.paramTypes.size() != argTypes.size()) {
            continue;
        }
        bool matchAll = true;
        for (int i = 0; i < (int)argTypes.size(); i++) {
            if (!canAssign(fn.paramTypes[i], argTypes[i])) {
                matchAll = false;
                break;
            }
        }
        if (matchAll) {
            compatible.push_back(fn);
        }
    }

    if ((int)compatible.size() == 1) {
        call.resolvedName = compatible[0].mangledName;
        return compatible[0].returnType;
    }
    if ((int)compatible.size() > 1) {
        reportError("Ambiguous call to overloaded function '" + call.funcName + "'",
                    call.line, call.column);
        return DataType::UNKNOWN;
    }

    reportError("No matching overload of function '" + call.funcName + "' for given argument types",
                call.line, call.column);
    return DataType::UNKNOWN;
}

} // namespace phoenix
