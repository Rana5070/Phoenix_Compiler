#ifndef PHOENIX_PARSER_H
#define PHOENIX_PARSER_H

#include "ast/AST.h"
#include "lexer/Lexer.h"

#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace phoenix {

// Stores a syntax error message and where it occurred
struct SyntaxError {
    std::string message;
    int line;
    int column;
};

// Manually implemented Recursive Descent Parser for Phoenix
class Parser {
public:
    explicit Parser(const std::vector<Token>& tokenList);

    // Parses the whole token list and returns the root ProgramNode AST
    std::unique_ptr<ProgramNode> parse();

    const std::vector<SyntaxError>& getErrors() const { return errors; }
    bool hasErrors() const { return !errors.empty(); }

    static void printErrors(const std::vector<SyntaxError>& errors, std::ostream& out = std::cout);

private:
    std::vector<Token> tokens;
    int currentPos;
    std::vector<SyntaxError> errors;

    // Token navigation helpers
    const Token& current() const;
    const Token& previous() const;
    bool isAtEnd() const;
    bool check(TokenType type) const;
    const Token& advance();
    bool match(TokenType type);
    bool expect(TokenType type, const std::string& errorMsg);

    // Helpers for newlines, semicolons, and error recovery
    void skipNewlines();
    void skipSeparators();
    bool isStatementEnd() const;
    void expectStatementEnd();
    void reportError(const std::string& msg, const Token& tok);
    void synchronize();

    // Type helpers
    bool isDataTypeToken(TokenType type) const;
    bool isAssignOpToken(TokenType type) const;
    DataType tokenToDataType(TokenType type) const;

    // Grammar rule methods (top-down recursive descent)
    std::unique_ptr<FunctionDecl> parseFunctionDecl();
    std::unique_ptr<BlockStmt> parseBlock();
    std::unique_ptr<StmtNode> parseStatement();

    std::unique_ptr<StmtNode> parseVarDecl(bool requireStmtEnd = true);
    std::unique_ptr<StmtNode> parseArrayDecl();
    std::unique_ptr<StmtNode> parseIdentifierStatement();
    std::unique_ptr<StmtNode> parseIfStmt();
    std::unique_ptr<StmtNode> parseSwitchStmt();
    std::unique_ptr<StmtNode> parseForStmt();
    std::unique_ptr<StmtNode> parseWhileStmt();
    std::unique_ptr<StmtNode> parseDoWhileStmt();
    std::unique_ptr<StmtNode> parseReturnStmt();
    std::unique_ptr<StmtNode> parseInputStmt();
    std::unique_ptr<StmtNode> parseShowStmt();

    // Expression parsing methods ordered from lowest to highest precedence
    std::unique_ptr<ExprNode> parseExpression();
    std::unique_ptr<ExprNode> parseOr();
    std::unique_ptr<ExprNode> parseAnd();
    std::unique_ptr<ExprNode> parseEquality();
    std::unique_ptr<ExprNode> parseRelational();
    std::unique_ptr<ExprNode> parseAdditive();
    std::unique_ptr<ExprNode> parseMultiplicative();
    std::unique_ptr<ExprNode> parseUnary();
    std::unique_ptr<ExprNode> parsePrimary();
    std::unique_ptr<ExprNode> parseCaseLiteral();
    std::vector<std::unique_ptr<ExprNode>> parseArgList();
};

} // namespace phoenix

#endif // PHOENIX_PARSER_H
