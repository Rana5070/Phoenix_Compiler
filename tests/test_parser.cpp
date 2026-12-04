#include "ast/AST.h"
#include "lexer/Lexer.h"
#include "parser/Parser.h"

#include <cassert>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>

using namespace phoenix;

// Helper to lex and parse a Phoenix source string in tests
static std::unique_ptr<ProgramNode> parseSource(const std::string& src, Parser** outParser = nullptr) {
    Lexer lexer(src);
    std::vector<Token> tokens = lexer.tokenize();
    assert(!lexer.hasErrors());

    // Caller only needs errors if outParser is passed, otherwise we check directly
    static std::unique_ptr<Parser> holder;
    holder = std::make_unique<Parser>(tokens);
    if (outParser) {
        *outParser = holder.get();
    }
    return holder->parse();
}

static void testOperatorPrecedenceAndAssociativity() {
    std::string src =
        "START Phoenix\n"
        "NUM a = 1 + 2 * 3\n"
        "NUM b = 10 - 3 - 2\n"
        "BOOL ok = a + 1 >= 7 AND NOT FALSE OR b == 5\n"
        "STOP\n";

    Parser* parser = nullptr;
    auto prog = parseSource(src, &parser);
    assert(!parser->hasErrors());
    assert((int)prog->mainStatements.size() == 3);

    // Check 1 + (2 * 3): top operator is '+', right child is '*'
    auto* declA = dynamic_cast<VarDeclStmt*>(prog->mainStatements[0].get());
    assert(declA != nullptr);
    auto* addExpr = dynamic_cast<BinaryExpr*>(declA->initializer.get());
    assert(addExpr != nullptr && addExpr->op == "+");
    auto* mulExpr = dynamic_cast<BinaryExpr*>(addExpr->right.get());
    assert(mulExpr != nullptr && mulExpr->op == "*");

    // Check (10 - 3) - 2: left-associative, so left child is also '-'
    auto* declB = dynamic_cast<VarDeclStmt*>(prog->mainStatements[1].get());
    assert(declB != nullptr);
    auto* outerSub = dynamic_cast<BinaryExpr*>(declB->initializer.get());
    assert(outerSub != nullptr && outerSub->op == "-");
    auto* innerSub = dynamic_cast<BinaryExpr*>(outerSub->left.get());
    assert(innerSub != nullptr && innerSub->op == "-");

    // Check OR has lower precedence than AND
    auto* declOk = dynamic_cast<VarDeclStmt*>(prog->mainStatements[2].get());
    assert(declOk != nullptr);
    auto* orExpr = dynamic_cast<BinaryExpr*>(declOk->initializer.get());
    assert(orExpr != nullptr && orExpr->op == "OR");
    auto* andExpr = dynamic_cast<BinaryExpr*>(orExpr->left.get());
    assert(andExpr != nullptr && andExpr->op == "AND");

    std::cout << "[PASS] testOperatorPrecedenceAndAssociativity\n";
}

static void testAllConstructsAndAstPrint() {
    std::string src =
        "NUM g = 5\n"
        "FUNCTION NUM add(NUM x, NUM y) {\n"
        "    RETURN x + y\n"
        "}\n"
        "FUNCTION VOID logMsg(TEXT m) {\n"
        "    SHOW m\n"
        "    RETURN\n"
        "}\n"
        "START Phoenix\n"
        "ARRAY NUM arr[3] = {1, 2, 3}\n"
        "ARRAY NUM autoArr[] = {4, 5}\n"
        "IF arr[0] < 2 {\n"
        "    arr[0] += 10\n"
        "} ELSE IF arr[0] == 2 {\n"
        "    SHOW \"Two\"\n"
        "} ELSE {\n"
        "    SHOW \"Other\"\n"
        "}\n"
        "SWITCH g {\n"
        "    CASE -1:\n"
        "        SHOW \"Neg\"\n"
        "        BREAK\n"
        "    DEFAULT:\n"
        "        SHOW \"Default\"\n"
        "}\n"
        "FOR (NUM i = 0; i < 3; i += 1) {\n"
        "    WHILE FALSE {\n"
        "        CONTINUE\n"
        "    }\n"
        "}\n"
        "DO {\n"
        "    INPUT arr[1]\n"
        "} WHILE g > 10\n"
        "logMsg(\"Done\")\n"
        "STOP\n";

    Parser* parser = nullptr;
    auto prog = parseSource(src, &parser);
    assert(!parser->hasErrors());

    assert((int)prog->globalDecls.size() == 1);
    assert((int)prog->functions.size() == 2);
    assert((int)prog->mainStatements.size() == 7);

    // Ensure AST printing works cleanly without crashes
    std::ostringstream oss;
    prog->print(oss);
    std::string treeText = oss.str();
    assert(treeText.find("Program(Phoenix)") != std::string::npos);
    assert(treeText.find("Function(NUM add(NUM x, NUM y))") != std::string::npos);
    assert(treeText.find("Switch") != std::string::npos);
    assert(treeText.find("DoWhile") != std::string::npos);

    std::cout << "[PASS] testAllConstructsAndAstPrint\n";
}

static void testSyntaxErrors() {
    // 1. Missing START Phoenix and missing '}'
    std::string bad1 =
        "NUM x = 10\n"
        "IF x > 5 {\n"
        "    SHOW x\n"
        "STOP\n";
    {
        Lexer lexer(bad1);
        Parser parser(lexer.tokenize());
        parser.parse();
        assert(parser.hasErrors());
    }

    // 2. Empty array size without initializer list & FUNCTION inside START Phoenix
    std::string bad2 =
        "START Phoenix\n"
        "ARRAY NUM emptyArr[]\n"
        "FUNCTION VOID inner() {\n"
        "}\n"
        "NUM a = 1 + * 2\n"
        "STOP\n";
    {
        Lexer lexer(bad2);
        Parser parser(lexer.tokenize());
        parser.parse();
        assert(parser.hasErrors());
        assert((int)parser.getErrors().size() >= 3);
    }

    std::cout << "[PASS] testSyntaxErrors\n";
}

static void testExampleFiles() {
    std::vector<std::string> files = {
        "examples/basic.phoenix",
        "examples/conditions.phoenix",
        "examples/loops.phoenix",
        "examples/functions.phoenix",
        "examples/arrays.phoenix"
    };

    for (const std::string& path : files) {
        std::string source;
        std::string err;
        bool ok = Lexer::loadFile(path, source, err);
        assert(ok);

        Lexer lexer(source);
        std::vector<Token> tokens = lexer.tokenize();
        assert(!lexer.hasErrors());

        Parser parser(tokens);
        auto prog = parser.parse();
        assert(!parser.hasErrors());
        assert(prog != nullptr);
    }

    std::cout << "[PASS] testExampleFiles (" << files.size() << " files parsed cleanly)\n";
}

int main() {
    testOperatorPrecedenceAndAssociativity();
    testAllConstructsAndAstPrint();
    testSyntaxErrors();
    testExampleFiles();

    std::cout << "\nAll Stage 3 Parser and AST tests passed!\n";
    return 0;
}
