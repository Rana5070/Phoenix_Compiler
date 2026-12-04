#include "ast/AST.h"
#include "codegen/CodeGenerator.h"
#include "intermediate/TACGenerator.h"
#include "lexer/Lexer.h"
#include "optimization/Optimizer.h"
#include "parser/Parser.h"
#include "semantic/DAGBuilder.h"
#include "semantic/SemanticAnalyzer.h"
#include "vm/VirtualMachine.h"

#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using namespace phoenix;

// Holds the outputs of all 7 compiler phases for the currently loaded program
struct CompilerState {
    bool hasCompiled = false;
    bool compileSuccess = false;
    std::string filePath;

    std::vector<Token> tokens;
    std::unique_ptr<ProgramNode> ast;
    SemanticAnalyzer semantic;
    DAGBuilder dag;
    std::vector<TACInstruction> tac;
    OptimizationReport optReport;
    std::vector<TargetInstruction> targetCode;
    int unoptimizedCost = 0;
    int optimizedCost = 0;
    int spillCount = 0;
};

// Runs Phases 2 through 7 on a Phoenix source file
static bool compileProgram(const std::string& path, CompilerState& state) {
    state = CompilerState();
    state.filePath = path;
    state.hasCompiled = true;

    std::string source;
    std::string loadErr;
    if (!Lexer::loadFile(path, source, loadErr)) {
        std::cout << "\nFile Error: " << loadErr << "\n";
        return false;
    }

    // Phase 2: Lexical Analysis
    Lexer lexer(source);
    state.tokens = lexer.tokenize();
    if (lexer.hasErrors()) {
        std::cout << "\n--- Lexical Errors Found ---\n";
        Lexer::printErrors(lexer.getErrors());
        return false;
    }

    // Phase 3: Syntax Analysis & AST Construction
    Parser parser(state.tokens);
    state.ast = parser.parse();
    if (parser.hasErrors() || !state.ast) {
        std::cout << "\n--- Syntax Errors Found ---\n";
        Parser::printErrors(parser.getErrors());
        return false;
    }

    // Phase 4: Semantic Analysis & DAG Construction
    state.semantic.analyze(*state.ast);
    if (state.semantic.hasErrors()) {
        std::cout << "\n--- Semantic Errors Found ---\n";
        SemanticAnalyzer::printErrors(state.semantic.getErrors());
        return false;
    }
    state.dag.buildFromProgram(*state.ast);

    // Phase 5: Three-Address Code Generation
    TACGenerator tacGen;
    state.tac = tacGen.generate(*state.ast);

    // Phase 6: Code Optimization
    Optimizer optimizer;
    state.optReport = optimizer.optimize(state.tac);

    // Phase 7: Target Code Generation (calculate both unoptimized & optimized costs)
    CodeGenerator unoptCG;
    unoptCG.generate(state.tac);
    state.unoptimizedCost = unoptCG.getTotalCost();

    CodeGenerator optCG;
    state.targetCode = optCG.generate(state.optReport.optimizedTAC);
    state.optimizedCost = optCG.getTotalCost();
    state.spillCount = optCG.getSpillCount();

    state.compileSuccess = true;
    return true;
}

static void printMenu() {
    std::cout << "\n=========================================\n"
              << "          PHOENIX COMPILER\n"
              << "       Compiler Construction Project\n"
              << "=========================================\n\n"
              << "1. Compile Phoenix Program\n"
              << "2. View Tokens\n"
              << "3. View Abstract Syntax Tree\n"
              << "4. View Intermediate Code\n"
              << "5. View Optimized Code\n"
              << "6. View Target Code\n"
              << "7. Execute Compiled Program\n"
              << "8. Exit\n\n"
              << "Enter your choice: ";
}

static bool requireCompiled(const CompilerState& state) {
    if (!state.hasCompiled) {
        std::cout << "\nPlease compile a Phoenix program first (Option 1).\n";
        return false;
    }
    if (!state.compileSuccess) {
        std::cout << "\nThe last compilation failed. Please fix errors and recompile.\n";
        return false;
    }
    return true;
}

int main(int argc, char* argv[]) {
    CompilerState state;

    // Optional command-line mode: phoenix_compiler.exe <file.phoenix> [--run]
    if (argc >= 2) {
        std::string path = argv[1];
        bool ok = compileProgram(path, state);
        if (!ok) {
            return 1;
        }
        std::cout << "Compiled '" << path << "' successfully.\n";
        if (argc >= 3 && std::string(argv[2]) == "--run") {
            VirtualMachine vm;
            if (!vm.execute(state.targetCode)) {
                std::cout << vm.getRuntimeError() << "\n";
                return 1;
            }
        }
        return 0;
    }

    int choice = 0;
    while (true) {
        printMenu();
        if (!(std::cin >> choice)) {
            std::cin.clear();
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            std::cout << "\nInvalid input. Please enter a number from 1 to 8.\n";
            continue;
        }
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

        if (choice == 1) {
            std::string filePath;
            std::cout << "Enter Phoenix source file path (e.g., examples/complete_demo.phoenix): ";
            std::getline(std::cin, filePath);

            if (compileProgram(filePath, state)) {
                std::cout << "\nCompilation Successful!\n";
                std::cout << "  Tokens generated     : " << state.tokens.size() << "\n";
                std::cout << "  Original TAC lines   : " << state.tac.size() << "\n";
                std::cout << "  Optimized TAC lines  : " << state.optReport.optimizedTAC.size() << "\n";
                std::cout << "  Target instructions  : " << state.targetCode.size() << "\n";
                std::cout << "  Target cost (before) : " << state.unoptimizedCost << "\n";
                std::cout << "  Target cost (after)  : " << state.optimizedCost << "\n";
            } else {
                std::cout << "\nCompilation failed.\n";
            }
        } else if (choice == 2) {
            if (!state.hasCompiled || state.tokens.empty()) {
                std::cout << "\nNo tokens available. Compile a file first (Option 1).\n";
            } else {
                std::cout << "\n=== LEXICAL TOKENS ===\n";
                Lexer::printTokens(state.tokens);
            }
        } else if (choice == 3) {
            if (requireCompiled(state)) {
                std::cout << "\n=== ABSTRACT SYNTAX TREE ===\n";
                state.ast->print(std::cout);
                std::cout << "\n=== SYMBOL TABLE ===\n";
                state.semantic.getSymbolTable().print(std::cout);
                std::cout << "\n=== EXPRESSION DAG ===\n";
                state.dag.print(std::cout);
            }
        } else if (choice == 4) {
            if (requireCompiled(state)) {
                std::cout << "\n=== INTERMEDIATE CODE (THREE-ADDRESS CODE) ===\n";
                TACGenerator::printTAC(state.tac);
            }
        } else if (choice == 5) {
            if (requireCompiled(state)) {
                std::cout << "\n";
                Optimizer::printReport(state.optReport);
            }
        } else if (choice == 6) {
            if (requireCompiled(state)) {
                std::cout << "\n";
                CodeGenerator::printTargetCode(state.targetCode, state.optimizedCost, state.spillCount);
                std::cout << "Unoptimized Cost   : " << state.unoptimizedCost << "\n";
            }
        } else if (choice == 7) {
            if (requireCompiled(state)) {
                std::cout << "\n=== PROGRAM OUTPUT ===\n";
                VirtualMachine vm;
                if (!vm.execute(state.targetCode)) {
                    std::cout << "\n" << vm.getRuntimeError() << "\n";
                }
                std::cout << "======================\n";
            }
        } else if (choice == 8) {
            std::cout << "Exiting Phoenix Compiler. Goodbye!\n";
            break;
        } else {
            std::cout << "\nPlease select a valid option (1-8).\n";
        }
    }

    return 0;
}
