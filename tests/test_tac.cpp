#include "ast/AST.h"
#include "intermediate/TACGenerator.h"
#include "lexer/Lexer.h"
#include "parser/Parser.h"
#include "semantic/SemanticAnalyzer.h"

#include <cassert>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace phoenix;

static std::vector<TACInstruction> compileToTAC(const std::string& src) {
    Lexer lexer(src);
    std::vector<Token> tokens = lexer.tokenize();
    assert(!lexer.hasErrors());

    Parser parser(tokens);
    auto prog = parser.parse();
    assert(!parser.hasErrors());

    SemanticAnalyzer sem;
    sem.analyze(*prog);
    assert(!sem.hasErrors());

    TACGenerator gen;
    return gen.generate(*prog);
}

static bool hasOpcode(const std::vector<TACInstruction>& code, const std::string& op) {
    for (const TACInstruction& instr : code) {
        if (instr.op == op) return true;
    }
    return false;
}

static std::string tacToString(const std::vector<TACInstruction>& code) {
    std::ostringstream oss;
    TACGenerator::printTAC(code, oss);
    return oss.str();
}

static void testBasicArithmeticAndIO() {
    std::string src =
        "START Phoenix\n"
        "NUM a = 10\n"
        "NUM b = 20\n"
        "NUM result = a + b\n"
        "INPUT a\n"
        "SHOW result\n"
        "STOP\n";

    auto tac = compileToTAC(src);
    std::string text = tacToString(tac);

    assert(text.find("a = 10") != std::string::npos);
    assert(text.find("b = 20") != std::string::npos);
    assert(text.find("t1 = a + b") != std::string::npos);
    assert(text.find("result = t1") != std::string::npos);
    assert(text.find("INPUT a") != std::string::npos);
    assert(text.find("PRINT result") != std::string::npos);
    assert(hasOpcode(tac, "HALT"));

    std::cout << "[PASS] testBasicArithmeticAndIO\n";
}

static void testConditionalsSwitchAndLoops() {
    std::string src =
        "START Phoenix\n"
        "NUM x = 2\n"
        "IF x > 0 {\n"
        "    IF x == 2 {\n"
        "        SHOW \"two\"\n"
        "    } ELSE {\n"
        "        SHOW \"pos\"\n"
        "    }\n"
        "}\n"
        "SWITCH x {\n"
        "    CASE 1:\n"
        "        SHOW 1\n"
        "        BREAK\n"
        "    DEFAULT:\n"
        "        SHOW 0\n"
        "}\n"
        "FOR (NUM i = 0; i < 3; i += 1) {\n"
        "    IF i == 1 { CONTINUE }\n"
        "}\n"
        "WHILE x > 0 { x -= 1 }\n"
        "DO {\n"
        "    x += 1\n"
        "    BREAK\n"
        "} WHILE x < 5\n"
        "STOP\n";

    auto tac = compileToTAC(src);
    assert(hasOpcode(tac, "IF_FALSE"));
    assert(hasOpcode(tac, "IF_TRUE"));
    assert(hasOpcode(tac, "GOTO"));
    assert(hasOpcode(tac, "LABEL"));

    std::cout << "[PASS] testConditionalsSwitchAndLoops\n";
}

static void testFunctionsArraysAndNestedCalls() {
    std::string src =
        "FUNCTION NUM add(NUM a, NUM b) {\n"
        "    RETURN a + b\n"
        "}\n"
        "FUNCTION FLOAT add(FLOAT a, FLOAT b) {\n"
        "    RETURN a + b\n"
        "}\n"
        "START Phoenix\n"
        "ARRAY NUM arr[3] = {10, 20, 30}\n"
        "arr[0] += 5\n"
        "NUM s = add(add(arr[0], arr[1]), 5)\n"
        "FLOAT f = add(1.5, 2.5)\n"
        "INPUT arr[2]\n"
        "SHOW s\n"
        "STOP\n";

    auto tac = compileToTAC(src);
    std::string text = tacToString(tac);

    assert(text.find("FUNC_BEGIN add__NUM_NUM") != std::string::npos);
    assert(text.find("FUNC_BEGIN add__FLOAT_FLOAT") != std::string::npos);
    assert(text.find("ALLOC arr[3]") != std::string::npos);
    assert(text.find("ARR_LOAD") != std::string::npos || text.find("arr[") != std::string::npos);
    assert(hasOpcode(tac, "ALLOC"));
    assert(hasOpcode(tac, "ARR_STORE"));
    assert(hasOpcode(tac, "ARR_LOAD"));
    assert(hasOpcode(tac, "INPUT_ARR"));
    assert(hasOpcode(tac, "PARAM"));
    assert(hasOpcode(tac, "CALL"));
    assert(hasOpcode(tac, "RET"));

    std::cout << "[PASS] testFunctionsArraysAndNestedCalls\n";
}

static void testAllExampleFilesTAC() {
    std::vector<std::string> files = {
        "examples/basic.phoenix",
        "examples/conditions.phoenix",
        "examples/loops.phoenix",
        "examples/functions.phoenix",
        "examples/arrays.phoenix"
    };

    for (const std::string& path : files) {
        std::string source, err;
        assert(Lexer::loadFile(path, source, err));
        auto tac = compileToTAC(source);
        assert(!tac.empty());
        assert(tac.back().op == "HALT");
    }

    std::cout << "[PASS] testAllExampleFilesTAC (5 files generated TAC cleanly)\n";
}

int main() {
    testBasicArithmeticAndIO();
    testConditionalsSwitchAndLoops();
    testFunctionsArraysAndNestedCalls();
    testAllExampleFilesTAC();

    std::cout << "\nAll Stage 5 TAC Generator tests passed!\n";
    return 0;
}
