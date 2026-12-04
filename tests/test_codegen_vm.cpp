#include "ast/AST.h"
#include "codegen/CodeGenerator.h"
#include "intermediate/TACGenerator.h"
#include "lexer/Lexer.h"
#include "optimization/Optimizer.h"
#include "parser/Parser.h"
#include "semantic/SemanticAnalyzer.h"
#include "vm/VirtualMachine.h"

#include <cassert>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace phoenix;

struct CompileResult {
    OptimizationReport optReport;
    std::vector<TargetInstruction> targetCode;
    int totalCost = 0;
    int spillCount = 0;
};

static CompileResult compileFull(const std::string& src) {
    Lexer lexer(src);
    std::vector<Token> tokens = lexer.tokenize();
    assert(!lexer.hasErrors());

    Parser parser(tokens);
    auto prog = parser.parse();
    assert(!parser.hasErrors());

    SemanticAnalyzer sem;
    sem.analyze(*prog);
    assert(!sem.hasErrors());

    TACGenerator tacGen;
    auto tac = tacGen.generate(*prog);

    Optimizer opt;
    OptimizationReport rep = opt.optimize(tac);

    CodeGenerator codeGen;
    auto target = codeGen.generate(rep.optimizedTAC);

    return {rep, target, codeGen.getTotalCost(), codeGen.getSpillCount()};
}

static std::string runSource(const std::string& src, const std::string& inputText = "") {
    CompileResult res = compileFull(src);
    std::istringstream in(inputText);
    std::ostringstream out;
    VirtualMachine vm;
    bool ok = vm.execute(res.targetCode, in, out);
    if (!ok) {
        std::cerr << "VM Error: " << vm.getRuntimeError() << std::endl;
    }
    assert(ok);
    return out.str();
}

static void testExampleProgramsExecution() {
    auto runFile = [](const std::string& path, const std::string& inputText) {
        std::string source, err;
        assert(Lexer::loadFile(path, source, err));
        return runSource(source, inputText);
    };

    // 1. basic.phoenix -> Eligible, 30
    assert(runFile("examples/basic.phoenix", "") == "Eligible\n30\n");

    // 2. conditions.phoenix -> Grade A, Second
    assert(runFile("examples/conditions.phoenix", "") == "Grade A\nSecond\n");

    // 3. loops.phoenix -> sum (1+2+4+5=12), count (3,2,1), tries (2)
    assert(runFile("examples/loops.phoenix", "") == "12\n3\n2\n1\n2\n");

    // 4. functions.phoenix -> banner, 60, 4
    assert(runFile("examples/functions.phoenix", "") == "Phoenix Functions Demo\n60\n4\n");

    // 5. arrays.phoenix with INPUT numbers[2] = 99 -> 10+99=109, 2, a
    assert(runFile("examples/arrays.phoenix", "99\n") == "109\n2\na\n");

    std::cout << "[PASS] testExampleProgramsExecution (all 5 example outputs verified)\n";
}

static void testRecursionAndControlFlow() {
    std::string src =
        "FUNCTION NUM factorial(NUM n) {\n"
        "    IF n <= 1 {\n"
        "        RETURN 1\n"
        "    }\n"
        "    RETURN n * factorial(n - 1)\n"
        "}\n"
        "START Phoenix\n"
        "NUM x = 0\n"
        "INPUT x\n"
        "SHOW factorial(x)\n"
        "STOP\n";

    assert(runSource(src, "5\n") == "120\n");
    assert(runSource(src, "1\n") == "1\n");

    // Verify loop-invariant hoisted temporaries execute accurately across loop blocks
    std::string licmSrc =
        "START Phoenix\n"
        "NUM a = 0\n"
        "NUM b = 0\n"
        "INPUT a\n"
        "INPUT b\n"
        "FOR (NUM i = 0; i < 3; i += 1) {\n"
        "    SHOW (a * b) + i\n"
        "}\n"
        "STOP\n";
    assert(runSource(licmSrc, "3 4\n") == "12\n13\n14\n");

    std::cout << "[PASS] testRecursionAndControlFlow\n";
}

static void testWideExpressionRegisterSpill() {
    // Use 10 runtime inputs in one expression so the 8-register allocator must spill safely
    std::string src =
        "START Phoenix\n"
        "NUM a = 0\n NUM b = 0\n NUM c = 0\n NUM d = 0\n NUM e = 0\n"
        "NUM f = 0\n NUM g = 0\n NUM h = 0\n NUM i = 0\n NUM j = 0\n"
        "INPUT a\n INPUT b\n INPUT c\n INPUT d\n INPUT e\n"
        "INPUT f\n INPUT g\n INPUT h\n INPUT i\n INPUT j\n"
        "NUM res = (a + b) * (c + d) + (e + f) * (g + h) + (i + j)\n"
        "SHOW res\n"
        "STOP\n";

    CompileResult res = compileFull(src);
    std::istringstream in("1 2 3 4 5 6 7 8 9 10");
    std::ostringstream out;
    VirtualMachine vm;
    assert(vm.execute(res.targetCode, in, out));
    // (1+2)*(3+4) + (5+6)*(7+8) + (9+10) = 21 + 165 + 19 = 205
    assert(out.str() == "205\n");

    std::cout << "[PASS] testWideExpressionRegisterSpill (spills=" << res.spillCount << ")\n";
}

static void testCostReductionAndRuntimeErrors() {
    // 1. Optimized TAC should produce lower target code cost than unoptimized TAC
    std::string optSrc =
        "START Phoenix\n"
        "NUM a = 10\n"
        "NUM b = 20\n"
        "NUM c = a + b * 2\n"
        "SHOW c\n"
        "STOP\n";
    CompileResult res = compileFull(optSrc);

    Lexer lexer(optSrc);
    Parser parser(lexer.tokenize());
    auto prog = parser.parse();
    SemanticAnalyzer sem;
    sem.analyze(*prog);
    TACGenerator tacGen;
    auto unoptTac = tacGen.generate(*prog);
    CodeGenerator unoptCG;
    unoptCG.generate(unoptTac);

    assert(res.totalCost < unoptCG.getTotalCost());

    // 2. Runtime array out-of-bounds must fail cleanly without crashing
    std::string oobSrc =
        "START Phoenix\n"
        "ARRAY NUM arr[3] = {1, 2, 3}\n"
        "NUM idx = 0\n"
        "INPUT idx\n"
        "SHOW arr[idx]\n"
        "STOP\n";
    {
        CompileResult oobRes = compileFull(oobSrc);
        std::istringstream in("5\n");
        std::ostringstream out;
        VirtualMachine vm;
        assert(!vm.execute(oobRes.targetCode, in, out));
        assert(vm.hasError());
    }

    // 3. Runtime division by zero must fail cleanly
    std::string divZeroSrc =
        "START Phoenix\n"
        "NUM x = 0\n"
        "INPUT x\n"
        "SHOW 10 / x\n"
        "STOP\n";
    {
        CompileResult dzRes = compileFull(divZeroSrc);
        std::istringstream in("0\n");
        std::ostringstream out;
        VirtualMachine vm;
        assert(!vm.execute(dzRes.targetCode, in, out));
        assert(vm.hasError());
    }

    std::cout << "[PASS] testCostReductionAndRuntimeErrors (unopt cost="
              << unoptCG.getTotalCost() << ", opt cost=" << res.totalCost << ")\n";
}

int main() {
    testExampleProgramsExecution();
    testRecursionAndControlFlow();
    testWideExpressionRegisterSpill();
    testCostReductionAndRuntimeErrors();

    std::cout << "\nAll Stage 7 CodeGen and Virtual Machine tests passed!\n";
    return 0;
}
