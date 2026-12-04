#include "lexer/Lexer.h"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

using namespace phoenix;

// Simple helper to verify a token's type and lexeme in one line
static void checkToken(const Token& tok, TokenType expectedType, const std::string& expectedLexeme) {
    assert(tok.type == expectedType);
    assert(tok.lexeme == expectedLexeme);
}

static void testKeywordsAndIdentifiers() {
    std::string src =
        "START Phoenix STOP\n"
        "NUM FLOAT CHAR TEXT BOOL VOID ARRAY FUNCTION RETURN\n"
        "IF ELSE SWITCH CASE DEFAULT BREAK CONTINUE FOR WHILE DO\n"
        "INPUT SHOW AND OR NOT TRUE FALSE\n"
        "phoenix age _temp2 myVar_1\n";

    Lexer lexer(src);
    std::vector<Token> tokens = lexer.tokenize();
    assert(!lexer.hasErrors());

    std::vector<TokenType> expected = {
        TokenType::KW_START, TokenType::KW_PHOENIX, TokenType::KW_STOP, TokenType::NEWLINE,
        TokenType::KW_NUM, TokenType::KW_FLOAT, TokenType::KW_CHAR, TokenType::KW_TEXT,
        TokenType::KW_BOOL, TokenType::KW_VOID, TokenType::KW_ARRAY, TokenType::KW_FUNCTION,
        TokenType::KW_RETURN, TokenType::NEWLINE,
        TokenType::KW_IF, TokenType::KW_ELSE, TokenType::KW_SWITCH, TokenType::KW_CASE,
        TokenType::KW_DEFAULT, TokenType::KW_BREAK, TokenType::KW_CONTINUE, TokenType::KW_FOR,
        TokenType::KW_WHILE, TokenType::KW_DO, TokenType::NEWLINE,
        TokenType::KW_INPUT, TokenType::KW_SHOW, TokenType::KW_AND, TokenType::KW_OR,
        TokenType::KW_NOT, TokenType::KW_TRUE, TokenType::KW_FALSE, TokenType::NEWLINE,
        TokenType::IDENTIFIER, TokenType::IDENTIFIER, TokenType::IDENTIFIER, TokenType::IDENTIFIER,
        TokenType::NEWLINE, TokenType::END_OF_FILE
    };

    assert(tokens.size() == expected.size());
    for (int i = 0; i < (int)expected.size(); i++) {
        assert(tokens[i].type == expected[i]);
    }

    // 'Phoenix' is a keyword, but lowercase 'phoenix' and 'age' should be identifiers
    checkToken(tokens[33], TokenType::IDENTIFIER, "phoenix");
    checkToken(tokens[34], TokenType::IDENTIFIER, "age");
    std::cout << "[PASS] testKeywordsAndIdentifiers\n";
}

static void testLiteralsOperatorsAndDelimiters() {
    std::string src =
        "NUM x = 42\r\n"
        "FLOAT y = 3.14\r\n"
        "CHAR c = '\\n'\r\n"
        "TEXT s = \"Hello\\tPhoenix\"\r\n"
        "x += 1 -= 2 *= 3 /= 4\r\n"
        "a + b - c * d / e % f\r\n"
        "> < >= <= == !=\r\n"
        "{ } ( ) [ ] , : ;\r\n";

    Lexer lexer(src);
    std::vector<Token> tokens = lexer.tokenize();
    assert(!lexer.hasErrors());

    // Check literal values and their line/column positions
    checkToken(tokens[3], TokenType::NUM_LIT, "42");
    assert(tokens[3].line == 1 && tokens[3].column == 9);

    checkToken(tokens[8], TokenType::FLOAT_LIT, "3.14");
    assert(tokens[8].line == 2 && tokens[8].column == 11);

    checkToken(tokens[13], TokenType::CHAR_LIT, "\n");
    checkToken(tokens[18], TokenType::TEXT_LIT, "Hello\tPhoenix");

    // Check compound assignment, arithmetic, relational, and delimiter tokens
    checkToken(tokens[21], TokenType::PLUS_ASSIGN, "+=");
    checkToken(tokens[23], TokenType::MINUS_ASSIGN, "-=");
    checkToken(tokens[25], TokenType::STAR_ASSIGN, "*=");
    checkToken(tokens[27], TokenType::SLASH_ASSIGN, "/=");

    checkToken(tokens[42], TokenType::GT, ">");
    checkToken(tokens[43], TokenType::LT, "<");
    checkToken(tokens[44], TokenType::GTE, ">=");
    checkToken(tokens[45], TokenType::LTE, "<=");
    checkToken(tokens[46], TokenType::EQ, "==");
    checkToken(tokens[47], TokenType::NEQ, "!=");

    checkToken(tokens[49], TokenType::LBRACE, "{");
    checkToken(tokens[57], TokenType::SEMICOLON, ";");

    std::cout << "[PASS] testLiteralsOperatorsAndDelimiters\n";
}

static void testCommentsAndLineColumns() {
    std::string src =
        "// leading comment\n"
        "\n"
        "NUM a = 10 // trailing comment\n"
        "SHOW a\n";

    Lexer lexer(src);
    std::vector<Token> tokens = lexer.tokenize();
    assert(!lexer.hasErrors());

    // Leading comments and blank lines are skipped, so 'NUM' is first at line 3, col 1
    checkToken(tokens[0], TokenType::KW_NUM, "NUM");
    assert(tokens[0].line == 3 && tokens[0].column == 1);

    checkToken(tokens[3], TokenType::NUM_LIT, "10");
    assert(tokens[4].type == TokenType::NEWLINE);

    checkToken(tokens[5], TokenType::KW_SHOW, "SHOW");
    assert(tokens[5].line == 4 && tokens[5].column == 1);
    std::cout << "[PASS] testCommentsAndLineColumns\n";
}

static void testInputBufferBoundary() {
    // Generate > 8 KB of source code so InputBuffer has to refill its 4 KB chunk twice
    std::string src;
    int lineCount = 600;
    for (int i = 0; i < lineCount; i++) {
        src += "NUM variable_" + std::to_string(i) + " = " + std::to_string(i) + "\n";
    }
    assert((int)src.size() > InputBuffer::BUFFER_SIZE * 2);

    Lexer lexer(src);
    std::vector<Token> tokens = lexer.tokenize();
    assert(!lexer.hasErrors());

    // Each line produces 5 tokens (NUM, id, =, number, NEWLINE), plus 1 EOF token at the end
    assert((int)tokens.size() == lineCount * 5 + 1);
    assert(tokens.back().type == TokenType::END_OF_FILE);
    std::cout << "[PASS] testInputBufferBoundary\n";
}

static void testLexicalErrors() {
    std::string src =
        "NUM bad1 = 12.\n"
        "NUM bad2 = 12.34.56\n"
        "NUM bad3 = 123abc\n"
        "TEXT s = \"unterminated\n"
        "CHAR e = ''\n"
        "CHAR m = 'ab'\n"
        "BOOL f = !TRUE\n"
        "NUM sym = @\n";

    Lexer lexer(src);
    lexer.tokenize();
    assert(lexer.hasErrors());
    assert((int)lexer.getErrors().size() == 8);

    std::cout << "[PASS] testLexicalErrors (" << lexer.getErrors().size() << " errors detected cleanly)\n";
}

static void testExampleFile() {
    std::string source;
    std::string err;
    bool loaded = Lexer::loadFile("examples/basic.phoenix", source, err);
    assert(loaded);

    Lexer lexer(source);
    std::vector<Token> tokens = lexer.tokenize();
    assert(!lexer.hasErrors());
    assert(!tokens.empty());
    assert(tokens.front().type == TokenType::KW_FUNCTION);
    assert(tokens.back().type == TokenType::END_OF_FILE);

    std::cout << "[PASS] testExampleFile\n";
}

int main() {
    testKeywordsAndIdentifiers();
    testLiteralsOperatorsAndDelimiters();
    testCommentsAndLineColumns();
    testInputBufferBoundary();
    testLexicalErrors();
    testExampleFile();

    std::cout << "\nAll Stage 2 Lexer tests passed!\n";
    return 0;
}
