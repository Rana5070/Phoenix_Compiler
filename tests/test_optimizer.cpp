#include "ast/AST.h"
#include "intermediate/TACGenerator.h"
#include "lexer/Lexer.h"
#include "optimization/Optimizer.h"
#include "parser/Parser.h"
#include "semantic/SemanticAnalyzer.h"

#include <cassert>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace phoenix;

static OptimizationReport runOptimizerOnSource(const std::string& src) {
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
    auto tac = gen.generate(*prog);

    Optimizer opt;
    return opt.optimize(tac);
}

static std::string tacText(const std::vector<TACInstruction>& code) {
    std::ostringstream oss;
    TACGenerator::printTAC(code, oss);
    return oss.str();
}

static void testConstantFoldingPropagationAndDCE() {
    std::string src =
        "START Phoenix\n"
        "NUM a = 10\n"
        "NUM b = 20\n"
        "NUM unused = a * 3\n"
        "NUM result = a + b\n"
        "IF FALSE {\n"
        "    SHOW 999\n"
        "}\n"
        "SHOW result\n"
        "STOP\n";

    OptimizationReport rep = runOptimizerOnSource(src);
    std::string optStr = tacText(rep.optimizedTAC);

    // 10 + 20 should be folded to 30, 'unused' and unreachable 999 eliminated
    assert(optStr.find("PRINT 30") != std::string::npos);
    assert(optStr.find("999") == std::string::npos);
    assert(optStr.find("unused") == std::string::npos);
    assert(rep.optimizedTAC.size() < rep.originalTAC.size());

    std::cout << "[PASS] testConstantFoldingPropagationAndDCE\n";
}

static void testDAGAndCSEAndStrengthReduction() {
    std::string src =
        "START Phoenix\n"
        "NUM x = 0\n"
        "NUM y = 0\n"
        "INPUT x\n"
        "INPUT y\n"
        "NUM z1 = (x + y) * 2\n"
        "NUM z2 = (x + y) + 0\n"
        "SHOW z1\n"
        "SHOW z2\n"
        "STOP\n";

    OptimizationReport rep = runOptimizerOnSource(src);

    // Count how many '+' operations on x and y remain; CSE should merge duplicate x + y,
    // and strength reduction converts '* 2' into '+'
    int addXYCount = 0;
    bool hasMul = false;
    for (const TACInstruction& instr : rep.optimizedTAC) {
        if (instr.op == "+" &&
            ((instr.arg1 == "x" && instr.arg2 == "y") ||
             (instr.arg1 == "y" && instr.arg2 == "x"))) {
            addXYCount++;
        }
        if (instr.op == "*") {
            hasMul = true;
        }
    }

    if (addXYCount != 1 || hasMul) {
        std::cerr << "DEBUG optimized TAC:\n" << tacText(rep.optimizedTAC) << std::endl;
    }
    assert(addXYCount == 1);
    assert(!hasMul); // '* 2' replaced by addition

    std::cout << "[PASS] testDAGAndCSEAndStrengthReduction\n";
}

static void testLoopInvariantCodeMotion() {
    std::string src =
        "START Phoenix\n"
        "NUM a = 0\n"
        "NUM b = 0\n"
        "INPUT a\n"
        "INPUT b\n"
        "FOR (NUM i = 0; i < 4; i += 1) {\n"
        "    NUM k = (a * b) + i\n"
        "    SHOW k\n"
        "}\n"
        "STOP\n";

    OptimizationReport rep = runOptimizerOnSource(src);

    // Find position of '*' (a * b) and the loop condition label 'L_for_cond'
    int mulPos = -1;
    int loopCondPos = -1;
    for (int i = 0; i < (int)rep.optimizedTAC.size(); i++) {
        if (rep.optimizedTAC[i].op == "*") {
            mulPos = i;
        }
        if (rep.optimizedTAC[i].op == "LABEL" &&
            rep.optimizedTAC[i].result.find("L_for_cond") == 0) {
            loopCondPos = i;
        }
    }

    // Loop-invariant 'a * b' must be hoisted before L_for_cond!
    assert(mulPos != -1 && loopCondPos != -1);
    assert(mulPos < loopCondPos);

    std::cout << "[PASS] testLoopInvariantCodeMotion\n";
}

static void testCFGAndAllExamples() {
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
        OptimizationReport rep = runOptimizerOnSource(source);
        assert(!rep.basicBlocks.empty());
        assert(rep.optimizedTAC.size() <= rep.originalTAC.size());
    }

    std::cout << "[PASS] testCFGAndAllExamples (5 files optimized cleanly)\n";
}

int main() {
    testConstantFoldingPropagationAndDCE();
    testDAGAndCSEAndStrengthReduction();
    testLoopInvariantCodeMotion();
    testCFGAndAllExamples();

    std::cout << "\nAll Stage 6 Optimizer tests passed!\n";
    return 0;
}
