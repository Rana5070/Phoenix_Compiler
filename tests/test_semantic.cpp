#include "ast/AST.h"
#include "lexer/Lexer.h"
#include "parser/Parser.h"
#include "semantic/DAGBuilder.h"
#include "semantic/SemanticAnalyzer.h"

#include <cassert>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace phoenix;

// Helper that lexes, parses, and runs semantic analysis on a code string
static std::unique_ptr<ProgramNode> analyzeSource(const std::string& src, SemanticAnalyzer& sem) {
    Lexer lexer(src);
    std::vector<Token> tokens = lexer.tokenize();
    assert(!lexer.hasErrors());

    Parser parser(tokens);
    auto prog = parser.parse();
    assert(!parser.hasErrors());

    sem.analyze(*prog);
    return prog;
}

static void testValidExamples() {
    std::vector<std::string> files = {
        "examples/basic.phoenix",
        "examples/conditions.phoenix",
        "examples/loops.phoenix",
        "examples/functions.phoenix",
        "examples/arrays.phoenix"
    };

    for (const std::string& path : files) {
        std::string source, err;
        bool loaded = Lexer::loadFile(path, source, err);
        assert(loaded);

        SemanticAnalyzer sem;
        analyzeSource(source, sem);
        if (sem.hasErrors()) {
            SemanticAnalyzer::printErrors(sem.getErrors());
        }
        assert(!sem.hasErrors());
    }

    std::cout << "[PASS] testValidExamples (all 5 example files valid)\n";
}

static void testScopesAndDeclarations() {
    // Same name in separate sibling blocks is valid
    std::string validSibling =
        "START Phoenix\n"
        "IF TRUE {\n"
        "    NUM x = 1\n"
        "} ELSE {\n"
        "    NUM x = 2\n"
        "}\n"
        "STOP\n";
    {
        SemanticAnalyzer sem;
        analyzeSource(validSibling, sem);
        assert(!sem.hasErrors());
    }

    // Undeclared and redeclared variables must produce semantic errors
    std::string invalidVars =
        "START Phoenix\n"
        "NUM a = 5\n"
        "NUM a = 10\n"
        "total = a + 1\n"
        "STOP\n";
    {
        SemanticAnalyzer sem;
        analyzeSource(invalidVars, sem);
        assert(sem.hasErrors());
        assert((int)sem.getErrors().size() == 2);
    }

    std::cout << "[PASS] testScopesAndDeclarations\n";
}

static void testTypesConversionAndOverloading() {
    // Widening NUM -> FLOAT, operator overloading (+ on TEXT), and function overloading
    std::string valid =
        "FUNCTION NUM calc(NUM a, NUM b) {\n"
        "    RETURN a + b\n"
        "}\n"
        "FUNCTION FLOAT calc(FLOAT a, FLOAT b) {\n"
        "    RETURN a + b\n"
        "}\n"
        "START Phoenix\n"
        "FLOAT f = 10\n"
        "FLOAT mixed = 5 + 2.5\n"
        "TEXT msg = \"Hello \" + \"Phoenix\"\n"
        "NUM r1 = calc(2, 3)\n"
        "FLOAT r2 = calc(2.5, 3.5)\n"
        "FLOAT r3 = calc(2, 3.5)\n"
        "STOP\n";
    {
        SemanticAnalyzer sem;
        auto prog = analyzeSource(valid, sem);
        assert(!sem.hasErrors());

        // Check that overloaded calls resolved to distinct mangled names
        auto* d1 = dynamic_cast<VarDeclStmt*>(prog->mainStatements[3].get());
        auto* c1 = dynamic_cast<CallExpr*>(d1->initializer.get());
        assert(c1->resolvedName == "calc__NUM_NUM");

        auto* d2 = dynamic_cast<VarDeclStmt*>(prog->mainStatements[4].get());
        auto* c2 = dynamic_cast<CallExpr*>(d2->initializer.get());
        assert(c2->resolvedName == "calc__FLOAT_FLOAT");

        // calc(2, 3.5) widens NUM -> FLOAT to match calc(FLOAT, FLOAT)
        auto* d3 = dynamic_cast<VarDeclStmt*>(prog->mainStatements[5].get());
        auto* c3 = dynamic_cast<CallExpr*>(d3->initializer.get());
        assert(c3->resolvedName == "calc__FLOAT_FLOAT");
    }

    // Type mismatch errors
    std::string invalid =
        "START Phoenix\n"
        "NUM x = 2.5\n"
        "NUM y = \"abc\"\n"
        "IF 10 {\n"
        "    SHOW x\n"
        "}\n"
        "BOOL badCmp = \"a\" < \"b\"\n"
        "STOP\n";
    {
        SemanticAnalyzer sem;
        analyzeSource(invalid, sem);
        assert(sem.hasErrors());
        assert((int)sem.getErrors().size() == 4);
    }

    std::cout << "[PASS] testTypesConversionAndOverloading\n";
}

static void testFunctionsArraysAndControlFlowErrors() {
    std::string bad =
        "FUNCTION NUM noRet(NUM x) {\n"
        "    NUM y = x + 1\n"
        "}\n"
        "FUNCTION VOID badRet() {\n"
        "    RETURN 5\n"
        "}\n"
        "START Phoenix\n"
        "ARRAY NUM arr[3] = {1, 2, 3, 4}\n"
        "NUM z = arr[5]\n"
        "NUM k = 10\n"
        "k[0] = 1\n"
        "BREAK\n"
        "CONTINUE\n"
        "RETURN 1\n"
        "SWITCH k {\n"
        "    CASE 1:\n"
        "        SHOW 1\n"
        "    CASE 1:\n"
        "        SHOW 2\n"
        "    CASE \"str\":\n"
        "        SHOW 3\n"
        "}\n"
        "STOP\n";

    SemanticAnalyzer sem;
    analyzeSource(bad, sem);
    assert(sem.hasErrors());
    assert((int)sem.getErrors().size() >= 9);

    std::cout << "[PASS] testFunctionsArraysAndControlFlowErrors ("
              << sem.getErrors().size() << " errors caught)\n";
}

static void testExpressionDAG() {
    // (a + b) * (b + a) should reuse a single '+' node for both subexpressions
    std::string src =
        "START Phoenix\n"
        "NUM a = 2\n"
        "NUM b = 3\n"
        "NUM result = (a + b) * (b + a)\n"
        "STOP\n";

    SemanticAnalyzer sem;
    auto prog = analyzeSource(src, sem);
    assert(!sem.hasErrors());

    auto* declResult = dynamic_cast<VarDeclStmt*>(prog->mainStatements[2].get());
    DAGBuilder dag;
    dag.buildFromExpr(declResult->initializer.get());

    // Leaves: 'a', 'b' (2 nodes) + '+' (1 shared node) + '*' (1 node) = 4 nodes total
    assert((int)dag.getNodes().size() == 4);

    std::cout << "[PASS] testExpressionDAG (shared subexpression collapsed to 4 DAG nodes)\n";
}

int main() {
    testValidExamples();
    testScopesAndDeclarations();
    testTypesConversionAndOverloading();
    testFunctionsArraysAndControlFlowErrors();
    testExpressionDAG();

    std::cout << "\nAll Stage 4 Semantic Analysis tests passed!\n";
    return 0;
}
