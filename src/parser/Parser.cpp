#include "parser/Parser.h"

namespace phoenix {

// ============================================================
// Token Navigation & Error Handling Helpers
// ============================================================

Parser::Parser(const std::vector<Token>& tokenList)
    : tokens(tokenList), currentPos(0) {
    // Safety guard in case an empty vector is ever passed in
    if (tokens.empty()) {
        tokens.push_back({TokenType::END_OF_FILE, "EOF", 1, 1});
    }
}

const Token& Parser::current() const {
    if (currentPos >= (int)tokens.size()) {
        return tokens.back();
    }
    return tokens[currentPos];
}

const Token& Parser::previous() const {
    if (currentPos <= 0) {
        return tokens[0];
    }
    return tokens[currentPos - 1];
}

bool Parser::isAtEnd() const {
    return current().type == TokenType::END_OF_FILE;
}

bool Parser::check(TokenType type) const {
    return current().type == type;
}

const Token& Parser::advance() {
    if (!isAtEnd()) {
        currentPos++;
    }
    return previous();
}

bool Parser::match(TokenType type) {
    if (check(type)) {
        advance();
        return true;
    }
    return false;
}

bool Parser::expect(TokenType type, const std::string& errorMsg) {
    if (check(type)) {
        advance();
        return true;
    }
    reportError(errorMsg, current());
    return false;
}

void Parser::skipNewlines() {
    while (check(TokenType::NEWLINE)) {
        advance();
    }
}

void Parser::skipSeparators() {
    while (check(TokenType::NEWLINE) || check(TokenType::SEMICOLON)) {
        advance();
    }
}

bool Parser::isStatementEnd() const {
    TokenType t = current().type;
    return t == TokenType::NEWLINE || t == TokenType::SEMICOLON ||
           t == TokenType::RBRACE || t == TokenType::KW_STOP ||
           t == TokenType::KW_CASE || t == TokenType::KW_DEFAULT ||
           t == TokenType::END_OF_FILE;
}

void Parser::expectStatementEnd() {
    if (match(TokenType::NEWLINE) || match(TokenType::SEMICOLON)) {
        return;
    }
    // Also allow statements right before '}', STOP, CASE, DEFAULT, or EOF
    if (check(TokenType::RBRACE) || check(TokenType::KW_STOP) ||
        check(TokenType::KW_CASE) || check(TokenType::KW_DEFAULT) || isAtEnd()) {
        return;
    }
    reportError("Expected newline or ';' at the end of statement", current());
    synchronize();
}

void Parser::reportError(const std::string& msg, const Token& tok) {
    errors.push_back({msg, tok.line, tok.column});
}

void Parser::synchronize() {
    // Skip tokens until we reach the start of the next statement or block boundary
    while (!isAtEnd()) {
        if (match(TokenType::NEWLINE) || match(TokenType::SEMICOLON)) {
            return;
        }
        TokenType t = current().type;
        if (t == TokenType::RBRACE || t == TokenType::KW_STOP ||
            t == TokenType::KW_START || t == TokenType::KW_FUNCTION ||
            t == TokenType::KW_IF || t == TokenType::KW_SWITCH ||
            t == TokenType::KW_CASE || t == TokenType::KW_DEFAULT ||
            t == TokenType::KW_FOR || t == TokenType::KW_WHILE ||
            t == TokenType::KW_DO || t == TokenType::KW_RETURN ||
            t == TokenType::KW_INPUT || t == TokenType::KW_SHOW ||
            t == TokenType::KW_ARRAY || isDataTypeToken(t)) {
            return;
        }
        advance();
    }
}

bool Parser::isDataTypeToken(TokenType type) const {
    return type == TokenType::KW_NUM || type == TokenType::KW_FLOAT ||
           type == TokenType::KW_CHAR || type == TokenType::KW_TEXT ||
           type == TokenType::KW_BOOL;
}

bool Parser::isAssignOpToken(TokenType type) const {
    return type == TokenType::ASSIGN || type == TokenType::PLUS_ASSIGN ||
           type == TokenType::MINUS_ASSIGN || type == TokenType::STAR_ASSIGN ||
           type == TokenType::SLASH_ASSIGN;
}

DataType Parser::tokenToDataType(TokenType type) const {
    switch (type) {
        case TokenType::KW_NUM:   return DataType::NUM;
        case TokenType::KW_FLOAT: return DataType::FLOAT;
        case TokenType::KW_CHAR:  return DataType::CHAR;
        case TokenType::KW_TEXT:  return DataType::TEXT;
        case TokenType::KW_BOOL:  return DataType::BOOL;
        case TokenType::KW_VOID:  return DataType::VOID;
        default:                  return DataType::UNKNOWN;
    }
}

void Parser::printErrors(const std::vector<SyntaxError>& errors, std::ostream& out) {
    for (const SyntaxError& err : errors) {
        out << "Syntax Error:\n"
            << err.message << "\n\n"
            << "Line: " << err.line << "\n"
            << "Column: " << err.column << "\n\n";
    }
}

// ============================================================
// Program & Top-Level Parsing
// ============================================================

std::unique_ptr<ProgramNode> Parser::parse() {
    auto program = std::make_unique<ProgramNode>();
    errors.clear();

    skipSeparators();

    // 1. Parse optional global declarations and FUNCTION definitions above START Phoenix
    while (!isAtEnd() && !check(TokenType::KW_START)) {
        if (check(TokenType::INVALID)) {
            advance();
        } else if (check(TokenType::KW_FUNCTION)) {
            auto fn = parseFunctionDecl();
            if (fn) {
                program->functions.push_back(std::move(fn));
            }
        } else if (isDataTypeToken(current().type)) {
            auto varDecl = parseVarDecl();
            if (varDecl) {
                program->globalDecls.push_back(std::move(varDecl));
            }
        } else if (check(TokenType::KW_ARRAY)) {
            auto arrDecl = parseArrayDecl();
            if (arrDecl) {
                program->globalDecls.push_back(std::move(arrDecl));
            }
        } else {
            reportError("Expected FUNCTION, global declaration, or 'START Phoenix'", current());
            advance();
            synchronize();
        }
        skipSeparators();
    }

    // 2. Expect the mandatory "START Phoenix" header
    if (!expect(TokenType::KW_START, "Expected 'START Phoenix' to begin the main program")) {
        return program;
    }
    expect(TokenType::KW_PHOENIX, "Expected 'Phoenix' after 'START'");
    skipSeparators();

    // 3. Parse all statements inside START Phoenix ... STOP
    while (!isAtEnd() && !check(TokenType::KW_STOP)) {
        if (check(TokenType::INVALID)) {
            advance();
            skipSeparators();
            continue;
        }
        auto stmt = parseStatement();
        if (stmt) {
            program->mainStatements.push_back(std::move(stmt));
        }
        skipSeparators();
    }

    // 4. Expect the mandatory "STOP" keyword at the end
    expect(TokenType::KW_STOP, "Expected 'STOP' at the end of the Phoenix program");
    skipSeparators();

    if (!isAtEnd()) {
        reportError("Unexpected code after 'STOP'", current());
    }

    return program;
}

std::unique_ptr<FunctionDecl> Parser::parseFunctionDecl() {
    Token fnTok = advance(); // consume FUNCTION

    if (!isDataTypeToken(current().type) && !check(TokenType::KW_VOID)) {
        reportError("Expected return type (NUM, FLOAT, CHAR, TEXT, BOOL, or VOID) after FUNCTION",
                    current());
        synchronize();
        return nullptr;
    }
    DataType retType = tokenToDataType(advance().type);

    if (!check(TokenType::IDENTIFIER)) {
        reportError("Expected function name", current());
        synchronize();
        return nullptr;
    }
    Token nameTok = advance();

    if (!expect(TokenType::LPAREN, "Expected '(' after function name")) {
        synchronize();
        return nullptr;
    }

    // Parse parameter list: (TYPE name, TYPE name, ...)
    std::vector<Param> params;
    if (!check(TokenType::RPAREN)) {
        do {
            if (!isDataTypeToken(current().type)) {
                reportError("Expected parameter data type", current());
                synchronize();
                return nullptr;
            }
            DataType pType = tokenToDataType(advance().type);

            if (!check(TokenType::IDENTIFIER)) {
                reportError("Expected parameter name", current());
                synchronize();
                return nullptr;
            }
            Token pName = advance();
            params.push_back({pType, pName.lexeme, pName.line, pName.column});
        } while (match(TokenType::COMMA));
    }

    if (!expect(TokenType::RPAREN, "Expected ')' after function parameters")) {
        synchronize();
        return nullptr;
    }

    auto body = parseBlock();
    if (!body) {
        return nullptr;
    }

    return std::make_unique<FunctionDecl>(
        retType, nameTok.lexeme, std::move(params), std::move(body), fnTok.line, fnTok.column);
}

std::unique_ptr<BlockStmt> Parser::parseBlock() {
    skipNewlines();
    Token openBrace = current();
    if (!expect(TokenType::LBRACE, "Expected '{' to start block")) {
        return nullptr;
    }

    auto block = std::make_unique<BlockStmt>(openBrace.line, openBrace.column);
    skipSeparators();

    while (!isAtEnd() && !check(TokenType::RBRACE)) {
        if (check(TokenType::KW_STOP)) {
            reportError("Missing '}' before 'STOP'", current());
            return block;
        }
        if (check(TokenType::INVALID)) {
            advance();
            skipSeparators();
            continue;
        }
        auto stmt = parseStatement();
        if (stmt) {
            block->statements.push_back(std::move(stmt));
        }
        skipSeparators();
    }

    expect(TokenType::RBRACE, "Expected '}' to close block");
    return block;
}

// ============================================================
// Statement Parsing
// ============================================================

std::unique_ptr<StmtNode> Parser::parseStatement() {
    Token tok = current();

    if (isDataTypeToken(tok.type)) {
        return parseVarDecl(true);
    }
    if (check(TokenType::KW_ARRAY)) {
        return parseArrayDecl();
    }
    if (check(TokenType::KW_IF)) {
        return parseIfStmt();
    }
    if (check(TokenType::KW_SWITCH)) {
        return parseSwitchStmt();
    }
    if (check(TokenType::KW_FOR)) {
        return parseForStmt();
    }
    if (check(TokenType::KW_WHILE)) {
        return parseWhileStmt();
    }
    if (check(TokenType::KW_DO)) {
        return parseDoWhileStmt();
    }
    if (check(TokenType::KW_RETURN)) {
        return parseReturnStmt();
    }
    if (check(TokenType::KW_BREAK)) {
        advance();
        expectStatementEnd();
        return std::make_unique<BreakStmt>(tok.line, tok.column);
    }
    if (check(TokenType::KW_CONTINUE)) {
        advance();
        expectStatementEnd();
        return std::make_unique<ContinueStmt>(tok.line, tok.column);
    }
    if (check(TokenType::KW_INPUT)) {
        return parseInputStmt();
    }
    if (check(TokenType::KW_SHOW)) {
        return parseShowStmt();
    }
    if (check(TokenType::IDENTIFIER)) {
        return parseIdentifierStatement();
    }
    if (check(TokenType::KW_FUNCTION)) {
        reportError("FUNCTION definitions must be placed above 'START Phoenix'", tok);
        advance();
        synchronize();
        return nullptr;
    }

    reportError("Unexpected token '" + tok.lexeme + "' in statement", tok);
    advance();
    synchronize();
    return nullptr;
}

std::unique_ptr<StmtNode> Parser::parseVarDecl(bool requireStmtEnd) {
    Token typeTok = advance();
    DataType varType = tokenToDataType(typeTok.type);

    if (!check(TokenType::IDENTIFIER)) {
        reportError("Expected variable name after type '" + typeTok.lexeme + "'", current());
        if (requireStmtEnd) synchronize();
        return nullptr;
    }
    Token nameTok = advance();

    std::unique_ptr<ExprNode> init = nullptr;
    if (match(TokenType::ASSIGN)) {
        init = parseExpression();
    }

    if (requireStmtEnd) {
        expectStatementEnd();
    }
    return std::make_unique<VarDeclStmt>(
        varType, nameTok.lexeme, std::move(init), typeTok.line, typeTok.column);
}

std::unique_ptr<StmtNode> Parser::parseArrayDecl() {
    Token arrTok = advance(); // consume ARRAY

    if (!isDataTypeToken(current().type)) {
        reportError("Expected element data type after 'ARRAY'", current());
        synchronize();
        return nullptr;
    }
    DataType elemType = tokenToDataType(advance().type);

    if (!check(TokenType::IDENTIFIER)) {
        reportError("Expected array name", current());
        synchronize();
        return nullptr;
    }
    Token nameTok = advance();

    if (!expect(TokenType::LBRACKET, "Expected '[' after array name")) {
        synchronize();
        return nullptr;
    }

    // Size can be omitted only when an initializer list { ... } is given
    std::unique_ptr<ExprNode> sizeExpr = nullptr;
    if (!check(TokenType::RBRACKET)) {
        sizeExpr = parseExpression();
    }

    if (!expect(TokenType::RBRACKET, "Expected ']' after array size")) {
        synchronize();
        return nullptr;
    }

    std::vector<std::unique_ptr<ExprNode>> initValues;
    if (match(TokenType::ASSIGN)) {
        if (!expect(TokenType::LBRACE, "Expected '{' for array initializer list")) {
            synchronize();
            return nullptr;
        }
        skipNewlines();
        if (!check(TokenType::RBRACE)) {
            do {
                skipNewlines();
                initValues.push_back(parseExpression());
                skipNewlines();
            } while (match(TokenType::COMMA));
        }
        expect(TokenType::RBRACE, "Expected '}' after array initializer list");
    } else if (!sizeExpr) {
        reportError("Array size cannot be empty without an initializer list", nameTok);
    }

    expectStatementEnd();
    return std::make_unique<ArrayDeclStmt>(
        elemType, nameTok.lexeme, std::move(sizeExpr), std::move(initValues), arrTok.line, arrTok.column);
}

std::unique_ptr<StmtNode> Parser::parseIdentifierStatement() {
    Token idTok = advance(); // consume IDENTIFIER

    // Case 1: Function call statement, e.g. greet("Ali")
    if (match(TokenType::LPAREN)) {
        std::vector<std::unique_ptr<ExprNode>> args = parseArgList();
        expect(TokenType::RPAREN, "Expected ')' after function arguments");
        expectStatementEnd();
        auto call = std::make_unique<CallExpr>(idTok.lexeme, std::move(args), idTok.line, idTok.column);
        return std::make_unique<ExprStmt>(std::move(call), idTok.line, idTok.column);
    }

    // Case 2: Array element assignment, e.g. numbers[0] = 10
    std::unique_ptr<ExprNode> indexExpr = nullptr;
    if (match(TokenType::LBRACKET)) {
        indexExpr = parseExpression();
        expect(TokenType::RBRACKET, "Expected ']' after array index");
    }

    // Case 3: Variable or array assignment operator (=, +=, -=, *=, /=)
    if (!isAssignOpToken(current().type)) {
        reportError("Expected '=', '[', or '(' after identifier '" + idTok.lexeme + "'", current());
        synchronize();
        return nullptr;
    }
    Token opTok = advance();
    auto rhs = parseExpression();
    expectStatementEnd();

    return std::make_unique<AssignStmt>(
        idTok.lexeme, std::move(indexExpr), opTok.lexeme, std::move(rhs), idTok.line, idTok.column);
}

std::unique_ptr<StmtNode> Parser::parseIfStmt() {
    Token ifTok = advance(); // consume IF
    auto cond = parseExpression();
    auto thenBlock = parseBlock();

    std::unique_ptr<StmtNode> elseBranch = nullptr;
    skipNewlines(); // Allow ELSE on the next line after '}'
    if (match(TokenType::KW_ELSE)) {
        skipNewlines();
        if (check(TokenType::KW_IF)) {
            elseBranch = parseIfStmt();
        } else {
            elseBranch = parseBlock();
        }
    }

    return std::make_unique<IfStmt>(
        std::move(cond), std::move(thenBlock), std::move(elseBranch), ifTok.line, ifTok.column);
}

std::unique_ptr<StmtNode> Parser::parseSwitchStmt() {
    Token swTok = advance(); // consume SWITCH
    auto expr = parseExpression();

    skipNewlines();
    if (!expect(TokenType::LBRACE, "Expected '{' after SWITCH expression")) {
        synchronize();
        return nullptr;
    }

    std::vector<SwitchCase> cases;
    bool seenDefault = false;
    skipSeparators();

    while (!isAtEnd() && !check(TokenType::RBRACE)) {
        if (check(TokenType::KW_CASE)) {
            Token caseTok = advance();
            auto caseVal = parseCaseLiteral();
            expect(TokenType::COLON, "Expected ':' after CASE value");
            skipSeparators();

            std::vector<std::unique_ptr<StmtNode>> stmts;
            while (!isAtEnd() && !check(TokenType::KW_CASE) &&
                   !check(TokenType::KW_DEFAULT) && !check(TokenType::RBRACE)) {
                auto s = parseStatement();
                if (s) {
                    stmts.push_back(std::move(s));
                }
                skipSeparators();
            }
            cases.push_back({false, std::move(caseVal), std::move(stmts), caseTok.line, caseTok.column});
        } else if (check(TokenType::KW_DEFAULT)) {
            Token defTok = advance();
            if (seenDefault) {
                reportError("Multiple DEFAULT branches in SWITCH statement", defTok);
            }
            seenDefault = true;
            expect(TokenType::COLON, "Expected ':' after DEFAULT");
            skipSeparators();

            std::vector<std::unique_ptr<StmtNode>> stmts;
            while (!isAtEnd() && !check(TokenType::KW_CASE) &&
                   !check(TokenType::KW_DEFAULT) && !check(TokenType::RBRACE)) {
                auto s = parseStatement();
                if (s) {
                    stmts.push_back(std::move(s));
                }
                skipSeparators();
            }
            cases.push_back({true, nullptr, std::move(stmts), defTok.line, defTok.column});
        } else {
            reportError("Expected 'CASE', 'DEFAULT', or '}' inside SWITCH", current());
            advance();
            skipSeparators();
        }
    }

    expect(TokenType::RBRACE, "Expected '}' at end of SWITCH");
    return std::make_unique<SwitchStmt>(std::move(expr), std::move(cases), swTok.line, swTok.column);
}

std::unique_ptr<StmtNode> Parser::parseForStmt() {
    Token forTok = advance(); // consume FOR
    expect(TokenType::LPAREN, "Expected '(' after FOR");

    // 1. Initialization clause (optional): variable declaration or assignment
    std::unique_ptr<StmtNode> init = nullptr;
    if (!check(TokenType::SEMICOLON)) {
        if (isDataTypeToken(current().type)) {
            init = parseVarDecl(false);
        } else if (check(TokenType::IDENTIFIER)) {
            Token idTok = advance();
            if (isAssignOpToken(current().type)) {
                Token opTok = advance();
                auto val = parseExpression();
                init = std::make_unique<AssignStmt>(
                    idTok.lexeme, nullptr, opTok.lexeme, std::move(val), idTok.line, idTok.column);
            } else {
                reportError("Expected assignment operator in FOR initializer", current());
            }
        } else {
            reportError("Invalid FOR loop initializer", current());
        }
    }
    expect(TokenType::SEMICOLON, "Expected ';' after FOR initializer");

    // 2. Condition clause (optional)
    std::unique_ptr<ExprNode> cond = nullptr;
    if (!check(TokenType::SEMICOLON)) {
        cond = parseExpression();
    }
    expect(TokenType::SEMICOLON, "Expected ';' after FOR condition");

    // 3. Update clause (optional): assignment such as i = i + 1 or i += 1
    std::unique_ptr<StmtNode> update = nullptr;
    if (!check(TokenType::RPAREN)) {
        if (check(TokenType::IDENTIFIER)) {
            Token idTok = advance();
            std::unique_ptr<ExprNode> idx = nullptr;
            if (match(TokenType::LBRACKET)) {
                idx = parseExpression();
                expect(TokenType::RBRACKET, "Expected ']' in FOR update");
            }
            if (isAssignOpToken(current().type)) {
                Token opTok = advance();
                auto val = parseExpression();
                update = std::make_unique<AssignStmt>(
                    idTok.lexeme, std::move(idx), opTok.lexeme, std::move(val), idTok.line, idTok.column);
            } else {
                reportError("Expected assignment operator in FOR update", current());
            }
        } else {
            reportError("Invalid FOR loop update expression", current());
        }
    }
    expect(TokenType::RPAREN, "Expected ')' after FOR clauses");

    auto body = parseBlock();
    return std::make_unique<ForStmt>(
        std::move(init), std::move(cond), std::move(update), std::move(body), forTok.line, forTok.column);
}

std::unique_ptr<StmtNode> Parser::parseWhileStmt() {
    Token wTok = advance(); // consume WHILE
    auto cond = parseExpression();
    auto body = parseBlock();
    return std::make_unique<WhileStmt>(std::move(cond), std::move(body), wTok.line, wTok.column);
}

std::unique_ptr<StmtNode> Parser::parseDoWhileStmt() {
    Token doTok = advance(); // consume DO
    auto body = parseBlock();
    skipNewlines();
    expect(TokenType::KW_WHILE, "Expected 'WHILE' after DO block");
    auto cond = parseExpression();
    expectStatementEnd();
    return std::make_unique<DoWhileStmt>(std::move(body), std::move(cond), doTok.line, doTok.column);
}

std::unique_ptr<StmtNode> Parser::parseReturnStmt() {
    Token retTok = advance(); // consume RETURN
    std::unique_ptr<ExprNode> val = nullptr;

    // Only parse a return expression if the statement did not already end
    if (!isStatementEnd()) {
        val = parseExpression();
    }
    expectStatementEnd();
    return std::make_unique<ReturnStmt>(std::move(val), retTok.line, retTok.column);
}

std::unique_ptr<StmtNode> Parser::parseInputStmt() {
    Token inTok = advance(); // consume INPUT
    if (!check(TokenType::IDENTIFIER)) {
        reportError("Expected variable name after 'INPUT'", current());
        synchronize();
        return nullptr;
    }
    Token idTok = advance();

    std::unique_ptr<ExprNode> idx = nullptr;
    if (match(TokenType::LBRACKET)) {
        idx = parseExpression();
        expect(TokenType::RBRACKET, "Expected ']' after array index in INPUT");
    }

    expectStatementEnd();
    return std::make_unique<InputStmt>(idTok.lexeme, std::move(idx), inTok.line, inTok.column);
}

std::unique_ptr<StmtNode> Parser::parseShowStmt() {
    Token showTok = advance(); // consume SHOW
    auto expr = parseExpression();
    expectStatementEnd();
    return std::make_unique<ShowStmt>(std::move(expr), showTok.line, showTok.column);
}

// ============================================================
// Expression Parsing (Precedence Climbing via Recursive Descent)
// ============================================================

std::unique_ptr<ExprNode> Parser::parseExpression() {
    return parseOr();
}

std::unique_ptr<ExprNode> Parser::parseOr() {
    auto left = parseAnd();
    while (match(TokenType::KW_OR)) {
        Token op = previous();
        auto right = parseAnd();
        left = std::make_unique<BinaryExpr>(op.lexeme, std::move(left), std::move(right), op.line, op.column);
    }
    return left;
}

std::unique_ptr<ExprNode> Parser::parseAnd() {
    auto left = parseEquality();
    while (match(TokenType::KW_AND)) {
        Token op = previous();
        auto right = parseEquality();
        left = std::make_unique<BinaryExpr>(op.lexeme, std::move(left), std::move(right), op.line, op.column);
    }
    return left;
}

std::unique_ptr<ExprNode> Parser::parseEquality() {
    auto left = parseRelational();
    while (match(TokenType::EQ) || match(TokenType::NEQ)) {
        Token op = previous();
        auto right = parseRelational();
        left = std::make_unique<BinaryExpr>(op.lexeme, std::move(left), std::move(right), op.line, op.column);
    }
    return left;
}

std::unique_ptr<ExprNode> Parser::parseRelational() {
    auto left = parseAdditive();
    while (match(TokenType::GT) || match(TokenType::LT) ||
           match(TokenType::GTE) || match(TokenType::LTE)) {
        Token op = previous();
        auto right = parseAdditive();
        left = std::make_unique<BinaryExpr>(op.lexeme, std::move(left), std::move(right), op.line, op.column);
    }
    return left;
}

std::unique_ptr<ExprNode> Parser::parseAdditive() {
    auto left = parseMultiplicative();
    while (match(TokenType::PLUS) || match(TokenType::MINUS)) {
        Token op = previous();
        auto right = parseMultiplicative();
        left = std::make_unique<BinaryExpr>(op.lexeme, std::move(left), std::move(right), op.line, op.column);
    }
    return left;
}

std::unique_ptr<ExprNode> Parser::parseMultiplicative() {
    auto left = parseUnary();
    while (match(TokenType::STAR) || match(TokenType::SLASH) || match(TokenType::PERCENT)) {
        Token op = previous();
        auto right = parseUnary();
        left = std::make_unique<BinaryExpr>(op.lexeme, std::move(left), std::move(right), op.line, op.column);
    }
    return left;
}

std::unique_ptr<ExprNode> Parser::parseUnary() {
    if (match(TokenType::KW_NOT) || match(TokenType::MINUS) || match(TokenType::PLUS)) {
        Token op = previous();
        auto operand = parseUnary();
        return std::make_unique<UnaryExpr>(op.lexeme, std::move(operand), op.line, op.column);
    }
    return parsePrimary();
}

std::unique_ptr<ExprNode> Parser::parsePrimary() {
    Token tok = current();

    // Literals
    if (match(TokenType::NUM_LIT) || match(TokenType::FLOAT_LIT) ||
        match(TokenType::CHAR_LIT) || match(TokenType::TEXT_LIT) ||
        match(TokenType::KW_TRUE) || match(TokenType::KW_FALSE)) {
        return std::make_unique<LiteralExpr>(tok.type, tok.lexeme, tok.line, tok.column);
    }

    // Parenthesized expression
    if (match(TokenType::LPAREN)) {
        auto inner = parseExpression();
        expect(TokenType::RPAREN, "Expected ')' after expression");
        return inner;
    }

    // Identifier: could be a function call, array access, or variable
    if (match(TokenType::IDENTIFIER)) {
        if (match(TokenType::LPAREN)) {
            auto args = parseArgList();
            expect(TokenType::RPAREN, "Expected ')' after arguments");
            return std::make_unique<CallExpr>(tok.lexeme, std::move(args), tok.line, tok.column);
        }
        if (match(TokenType::LBRACKET)) {
            auto idx = parseExpression();
            expect(TokenType::RBRACKET, "Expected ']' after array index");
            return std::make_unique<ArrayAccessExpr>(tok.lexeme, std::move(idx), tok.line, tok.column);
        }
        return std::make_unique<VarExpr>(tok.lexeme, tok.line, tok.column);
    }

    reportError("Expected expression, found '" + tok.lexeme + "'", tok);
    if (!isAtEnd() && !isStatementEnd()) {
        advance();
    }
    return std::make_unique<LiteralExpr>(TokenType::NUM_LIT, "0", tok.line, tok.column);
}

std::unique_ptr<ExprNode> Parser::parseCaseLiteral() {
    Token tok = current();

    // Allow negative numeric constants in CASE labels, e.g. CASE -1:
    if (match(TokenType::MINUS)) {
        Token numTok = current();
        if (match(TokenType::NUM_LIT) || match(TokenType::FLOAT_LIT)) {
            auto lit = std::make_unique<LiteralExpr>(numTok.type, numTok.lexeme, numTok.line, numTok.column);
            return std::make_unique<UnaryExpr>("-", std::move(lit), tok.line, tok.column);
        }
        reportError("Expected number after '-' in CASE label", numTok);
        return std::make_unique<LiteralExpr>(TokenType::NUM_LIT, "0", tok.line, tok.column);
    }

    if (match(TokenType::NUM_LIT) || match(TokenType::FLOAT_LIT) ||
        match(TokenType::CHAR_LIT) || match(TokenType::TEXT_LIT) ||
        match(TokenType::KW_TRUE) || match(TokenType::KW_FALSE)) {
        return std::make_unique<LiteralExpr>(tok.type, tok.lexeme, tok.line, tok.column);
    }

    reportError("Expected constant literal in CASE label", tok);
    return std::make_unique<LiteralExpr>(TokenType::NUM_LIT, "0", tok.line, tok.column);
}

std::vector<std::unique_ptr<ExprNode>> Parser::parseArgList() {
    std::vector<std::unique_ptr<ExprNode>> args;
    if (check(TokenType::RPAREN)) {
        return args;
    }
    do {
        args.push_back(parseExpression());
    } while (match(TokenType::COMMA));
    return args;
}

} // namespace phoenix
