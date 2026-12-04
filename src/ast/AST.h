#ifndef PHOENIX_AST_H
#define PHOENIX_AST_H

#include "lexer/Lexer.h"

#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace phoenix {

// Data types supported by Phoenix variables, arrays, and function return types
enum class DataType {
    NUM,
    FLOAT,
    CHAR,
    TEXT,
    BOOL,
    VOID,
    UNKNOWN
};

std::string dataTypeToString(DataType type);

// Base class for every node in the Abstract Syntax Tree
class ASTNode {
public:
    int line;
    int column;

    ASTNode(int l = 0, int c = 0) : line(l), column(c) {}
    virtual ~ASTNode() = default;

    // Prints this node and its children in a readable tree format
    virtual void print(std::ostream& out, int indent = 0) const = 0;
};

// Base class for all expression nodes (anything that produces a value)
class ExprNode : public ASTNode {
public:
    // Filled in later during Semantic Analysis (Phase 4)
    DataType inferredType = DataType::UNKNOWN;

    ExprNode(int l = 0, int c = 0) : ASTNode(l, c) {}
};

// Base class for all statement nodes (actions, declarations, control flow)
class StmtNode : public ASTNode {
public:
    StmtNode(int l = 0, int c = 0) : ASTNode(l, c) {}
};

// -------------------- Expression Nodes --------------------

// Constant value such as 10, 3.14, 'A', "Hello", or TRUE
class LiteralExpr : public ExprNode {
public:
    TokenType literalType;
    std::string value;

    LiteralExpr(TokenType t, const std::string& val, int l, int c)
        : ExprNode(l, c), literalType(t), value(val) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// Variable reference such as age
class VarExpr : public ExprNode {
public:
    std::string name;

    VarExpr(const std::string& n, int l, int c)
        : ExprNode(l, c), name(n) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// Array element read such as numbers[0]
class ArrayAccessExpr : public ExprNode {
public:
    std::string name;
    std::unique_ptr<ExprNode> index;

    ArrayAccessExpr(const std::string& n, std::unique_ptr<ExprNode> idx, int l, int c)
        : ExprNode(l, c), name(n), index(std::move(idx)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// Unary operation such as -x, +x, or NOT passed
class UnaryExpr : public ExprNode {
public:
    std::string op;
    std::unique_ptr<ExprNode> operand;

    UnaryExpr(const std::string& o, std::unique_ptr<ExprNode> expr, int l, int c)
        : ExprNode(l, c), op(o), operand(std::move(expr)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// Binary operation such as a + b, age >= 18, or x AND y
class BinaryExpr : public ExprNode {
public:
    std::string op;
    std::unique_ptr<ExprNode> left;
    std::unique_ptr<ExprNode> right;

    BinaryExpr(const std::string& o,
               std::unique_ptr<ExprNode> lhs,
               std::unique_ptr<ExprNode> rhs,
               int l,
               int c)
        : ExprNode(l, c), op(o), left(std::move(lhs)), right(std::move(rhs)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// Function call such as add(10, 20)
class CallExpr : public ExprNode {
public:
    std::string funcName;
    std::vector<std::unique_ptr<ExprNode>> args;
    // Set during Semantic Analysis to identify the exact overloaded function
    std::string resolvedName;

    CallExpr(const std::string& fn,
             std::vector<std::unique_ptr<ExprNode>> arguments,
             int l,
             int c)
        : ExprNode(l, c), funcName(fn), args(std::move(arguments)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// -------------------- Statement Nodes --------------------

// Brace-enclosed block: { stmt1 stmt2 ... }
class BlockStmt : public StmtNode {
public:
    std::vector<std::unique_ptr<StmtNode>> statements;

    BlockStmt(int l = 0, int c = 0) : StmtNode(l, c) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// Variable declaration: NUM age = 20  (or NUM age)
class VarDeclStmt : public StmtNode {
public:
    DataType varType;
    std::string name;
    std::unique_ptr<ExprNode> initializer; // nullptr if not initialized

    VarDeclStmt(DataType t,
                const std::string& n,
                std::unique_ptr<ExprNode> init,
                int l,
                int c)
        : StmtNode(l, c), varType(t), name(n), initializer(std::move(init)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// Array declaration: ARRAY NUM numbers[5]  or  ARRAY NUM numbers[3] = {1, 2, 3}
class ArrayDeclStmt : public StmtNode {
public:
    DataType elemType;
    std::string name;
    std::unique_ptr<ExprNode> sizeExpr; // nullptr if written as []
    std::vector<std::unique_ptr<ExprNode>> initValues;

    ArrayDeclStmt(DataType t,
                  const std::string& n,
                  std::unique_ptr<ExprNode> size,
                  std::vector<std::unique_ptr<ExprNode>> values,
                  int l,
                  int c)
        : StmtNode(l, c),
          elemType(t),
          name(n),
          sizeExpr(std::move(size)),
          initValues(std::move(values)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// Assignment to a variable or array element: x = 10, x += 2, or arr[0] = 5
class AssignStmt : public StmtNode {
public:
    std::string targetName;
    std::unique_ptr<ExprNode> indexExpr; // nullptr for normal variable assignment
    std::string op;                      // "=", "+=", "-=", "*=", "/="
    std::unique_ptr<ExprNode> value;

    AssignStmt(const std::string& target,
               std::unique_ptr<ExprNode> idx,
               const std::string& assignOp,
               std::unique_ptr<ExprNode> val,
               int l,
               int c)
        : StmtNode(l, c),
          targetName(target),
          indexExpr(std::move(idx)),
          op(assignOp),
          value(std::move(val)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// Standalone expression statement (used for function calls like greet("Ali"))
class ExprStmt : public StmtNode {
public:
    std::unique_ptr<ExprNode> expr;

    ExprStmt(std::unique_ptr<ExprNode> e, int l, int c)
        : StmtNode(l, c), expr(std::move(e)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// Conditional statement: IF cond { ... } ELSE { ... }
class IfStmt : public StmtNode {
public:
    std::unique_ptr<ExprNode> condition;
    std::unique_ptr<BlockStmt> thenBlock;
    std::unique_ptr<StmtNode> elseBranch; // BlockStmt, nested IfStmt, or nullptr

    IfStmt(std::unique_ptr<ExprNode> cond,
           std::unique_ptr<BlockStmt> thenBlk,
           std::unique_ptr<StmtNode> elseBlk,
           int l,
           int c)
        : StmtNode(l, c),
          condition(std::move(cond)),
          thenBlock(std::move(thenBlk)),
          elseBranch(std::move(elseBlk)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// One CASE or DEFAULT branch inside a SWITCH statement
struct SwitchCase {
    bool isDefault;
    std::unique_ptr<ExprNode> caseValue; // nullptr when isDefault is true
    std::vector<std::unique_ptr<StmtNode>> statements;
    int line;
    int column;
};

// Selection statement: SWITCH expr { CASE ... DEFAULT: ... }
class SwitchStmt : public StmtNode {
public:
    std::unique_ptr<ExprNode> expr;
    std::vector<SwitchCase> cases;

    SwitchStmt(std::unique_ptr<ExprNode> e, std::vector<SwitchCase> cList, int l, int c)
        : StmtNode(l, c), expr(std::move(e)), cases(std::move(cList)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// FOR (init; condition; update) { body }
class ForStmt : public StmtNode {
public:
    std::unique_ptr<StmtNode> init;      // VarDeclStmt, AssignStmt, or nullptr
    std::unique_ptr<ExprNode> condition; // nullptr if omitted
    std::unique_ptr<StmtNode> update;    // AssignStmt or nullptr
    std::unique_ptr<BlockStmt> body;

    ForStmt(std::unique_ptr<StmtNode> i,
            std::unique_ptr<ExprNode> cond,
            std::unique_ptr<StmtNode> upd,
            std::unique_ptr<BlockStmt> b,
            int l,
            int c)
        : StmtNode(l, c),
          init(std::move(i)),
          condition(std::move(cond)),
          update(std::move(upd)),
          body(std::move(b)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// WHILE condition { body }
class WhileStmt : public StmtNode {
public:
    std::unique_ptr<ExprNode> condition;
    std::unique_ptr<BlockStmt> body;

    WhileStmt(std::unique_ptr<ExprNode> cond, std::unique_ptr<BlockStmt> b, int l, int c)
        : StmtNode(l, c), condition(std::move(cond)), body(std::move(b)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// DO { body } WHILE condition
class DoWhileStmt : public StmtNode {
public:
    std::unique_ptr<BlockStmt> body;
    std::unique_ptr<ExprNode> condition;

    DoWhileStmt(std::unique_ptr<BlockStmt> b, std::unique_ptr<ExprNode> cond, int l, int c)
        : StmtNode(l, c), body(std::move(b)), condition(std::move(cond)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// RETURN expr (or bare RETURN for VOID functions)
class ReturnStmt : public StmtNode {
public:
    std::unique_ptr<ExprNode> value; // nullptr for bare RETURN

    ReturnStmt(std::unique_ptr<ExprNode> val, int l, int c)
        : StmtNode(l, c), value(std::move(val)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

class BreakStmt : public StmtNode {
public:
    BreakStmt(int l, int c) : StmtNode(l, c) {}
    void print(std::ostream& out, int indent = 0) const override;
};

class ContinueStmt : public StmtNode {
public:
    ContinueStmt(int l, int c) : StmtNode(l, c) {}
    void print(std::ostream& out, int indent = 0) const override;
};

// INPUT age  or  INPUT numbers[0]
class InputStmt : public StmtNode {
public:
    std::string targetName;
    std::unique_ptr<ExprNode> indexExpr; // nullptr for normal variable

    InputStmt(const std::string& target, std::unique_ptr<ExprNode> idx, int l, int c)
        : StmtNode(l, c), targetName(target), indexExpr(std::move(idx)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// SHOW expr
class ShowStmt : public StmtNode {
public:
    std::unique_ptr<ExprNode> expr;

    ShowStmt(std::unique_ptr<ExprNode> e, int l, int c)
        : StmtNode(l, c), expr(std::move(e)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// -------------------- Top-Level Declarations & Program --------------------

struct Param {
    DataType type;
    std::string name;
    int line;
    int column;
};

// FUNCTION ReturnType name(param1, param2, ...) { body }
class FunctionDecl : public ASTNode {
public:
    DataType returnType;
    std::string name;
    std::vector<Param> params;
    std::unique_ptr<BlockStmt> body;

    FunctionDecl(DataType ret,
                 const std::string& n,
                 std::vector<Param> p,
                 std::unique_ptr<BlockStmt> b,
                 int l,
                 int c)
        : ASTNode(l, c),
          returnType(ret),
          name(n),
          params(std::move(p)),
          body(std::move(b)) {}

    void print(std::ostream& out, int indent = 0) const override;
};

// Root of the AST: global declarations/functions above START Phoenix, plus main statements
class ProgramNode : public ASTNode {
public:
    std::vector<std::unique_ptr<StmtNode>> globalDecls;
    std::vector<std::unique_ptr<FunctionDecl>> functions;
    std::vector<std::unique_ptr<StmtNode>> mainStatements;

    ProgramNode() : ASTNode(1, 1) {}

    void print(std::ostream& out, int indent = 0) const override;
};

} // namespace phoenix

#endif // PHOENIX_AST_H
