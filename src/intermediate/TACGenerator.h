#ifndef PHOENIX_TAC_GENERATOR_H
#define PHOENIX_TAC_GENERATOR_H

#include "ast/AST.h"

#include <iostream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace phoenix {

// One Three-Address Code (TAC) instruction stored as a quadruple:
// (op, arg1, arg2, result)
struct TACInstruction {
    std::string op;
    std::string arg1;
    std::string arg2;
    std::string result;
    DataType dataType = DataType::UNKNOWN; // Helpful for INPUT / typed VM ops

    std::string toString() const;
};

// Phase 5: Translates the AST into a linear sequence of Three-Address Code instructions
class TACGenerator {
public:
    TACGenerator();

    // Generates TAC for the full ProgramNode
    std::vector<TACInstruction> generate(const ProgramNode& program);

    const std::vector<TACInstruction>& getInstructions() const { return instructions; }
    static void printTAC(const std::vector<TACInstruction>& code, std::ostream& out = std::cout);

private:
    std::vector<TACInstruction> instructions;
    int tempCounter;
    int labelCounter;

    // Tracks variable names per lexical scope so shadowed names don't collide in TAC
    std::vector<std::unordered_map<std::string, std::string>> varScopes;
    std::unordered_set<std::string> usedVarNames;
    std::unordered_map<std::string, DataType> varTypes;

    // Stacks of target labels for BREAK and CONTINUE inside nested loops / switches
    std::vector<std::string> breakLabels;
    std::vector<std::string> continueLabels;

    std::string newTemp();
    std::string newLabel(const std::string& prefix = "L");
    void emit(const std::string& op,
              const std::string& arg1 = "",
              const std::string& arg2 = "",
              const std::string& result = "",
              DataType type = DataType::UNKNOWN);

    // Scope & variable name helpers
    void enterScope();
    void exitScope();
    std::string declareVar(const std::string& sourceName, DataType type);
    std::string resolveVar(const std::string& sourceName) const;
    DataType getVarType(const std::string& tacName) const;
    std::string defaultLiteralForType(DataType type) const;

    // Code generation methods for declarations, statements, and expressions
    void genFunction(const FunctionDecl& fn);
    void genBlock(const BlockStmt& block);
    void genStatement(const StmtNode& stmt);

    void genVarDecl(const VarDeclStmt& decl);
    void genArrayDecl(const ArrayDeclStmt& decl);
    void genAssign(const AssignStmt& assign);
    void genIf(const IfStmt& ifStmt);
    void genSwitch(const SwitchStmt& sw);
    void genFor(const ForStmt& forStmt);
    void genWhile(const WhileStmt& whileStmt);
    void genDoWhile(const DoWhileStmt& doStmt);
    void genReturn(const ReturnStmt& ret);
    void genInput(const InputStmt& in);
    void genShow(const ShowStmt& show);

    std::string genExpression(const ExprNode& expr);
    std::string formatLiteral(const LiteralExpr& lit) const;
};

} // namespace phoenix

#endif // PHOENIX_TAC_GENERATOR_H
