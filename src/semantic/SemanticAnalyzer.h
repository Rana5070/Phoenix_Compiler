#ifndef PHOENIX_SEMANTIC_ANALYZER_H
#define PHOENIX_SEMANTIC_ANALYZER_H

#include "ast/AST.h"
#include "semantic/SymbolTable.h"

#include <iostream>
#include <string>
#include <vector>

namespace phoenix {

// Stores a semantic error message and source location
struct SemanticError {
    std::string message;
    int line;
    int column;
};

// Phase 4: Performs Syntax-Directed Translation (attribute evaluation),
// symbol table management, type checking, and semantic validation.
class SemanticAnalyzer {
public:
    SemanticAnalyzer();

    // Runs semantic analysis across the whole AST
    void analyze(ProgramNode& program);

    const SymbolTable& getSymbolTable() const { return symbolTable; }
    const std::vector<SemanticError>& getErrors() const { return errors; }
    bool hasErrors() const { return !errors.empty(); }

    static void printErrors(const std::vector<SemanticError>& errors, std::ostream& out = std::cout);

private:
    SymbolTable symbolTable;
    std::vector<SemanticError> errors;

    // Inherited attributes (L-attributed context passed down the AST)
    bool insideFunction;
    DataType currentReturnType;
    int loopDepth;
    int switchDepth;

    void reportError(const std::string& msg, int line, int col);

    // Type equivalence and implicit conversion helpers
    bool isNumeric(DataType t) const;
    bool areEquivalent(DataType a, DataType b) const;
    bool canAssign(DataType target, DataType source) const;
    DataType widerNumericType(DataType a, DataType b) const;

    // Compile-time constant integer helper for array size and bounds checking
    bool evalConstInt(const ExprNode* expr, int& outValue) const;
    bool hasGuaranteedReturn(const StmtNode* stmt) const;

    // AST traversal methods
    void registerFunction(FunctionDecl& fn);
    void analyzeFunction(FunctionDecl& fn);
    void analyzeBlock(BlockStmt& block, const std::string& scopeName);
    void analyzeStatement(StmtNode& stmt);

    void analyzeVarDecl(VarDeclStmt& decl);
    void analyzeArrayDecl(ArrayDeclStmt& decl);
    void analyzeAssign(AssignStmt& assign);
    void analyzeIf(IfStmt& ifStmt);
    void analyzeSwitch(SwitchStmt& sw);
    void analyzeFor(ForStmt& forStmt);
    void analyzeWhile(WhileStmt& whileStmt);
    void analyzeDoWhile(DoWhileStmt& doStmt);
    void analyzeReturn(ReturnStmt& ret);
    void analyzeInput(InputStmt& in);
    void analyzeShow(ShowStmt& show);

    // Expression analysis (synthesizes DataType bottom-up -> S-attributed)
    DataType analyzeExpression(ExprNode& expr);
    DataType analyzeLiteral(LiteralExpr& lit);
    DataType analyzeVar(VarExpr& var);
    DataType analyzeArrayAccess(ArrayAccessExpr& access);
    DataType analyzeUnary(UnaryExpr& unary);
    DataType analyzeBinary(BinaryExpr& bin);
    DataType analyzeCall(CallExpr& call);
};

} // namespace phoenix

#endif // PHOENIX_SEMANTIC_ANALYZER_H
