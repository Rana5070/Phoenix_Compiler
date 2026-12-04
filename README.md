# Phoenix Compiler (`CS 4031` Semester Project)

A complete C++17 compiler and virtual machine for the custom **Phoenix** programming language, implementing all seven mandatory phases of Compiler Construction from scratch using only the C++ standard library.

---

## Compiler Pipeline
```text
Phoenix Source (.phoenix)
  -> Lexer (InputBuffer + Scanner)
  -> Recursive Descent Parser -> AST
  -> Semantic Analyzer (SymbolTable + Type Checking + Overloading + DAGBuilder)
  -> Three-Address Code (TACGenerator)
  -> Code Optimizer (Basic Blocks, CFG, Folding, Propagation, DAG/CSE, LICM, Global Liveness DCE, Peephole)
  -> Target Code Generator (8-Register Allocator R0-R7, Cost Calculator, DAG Scheduler)
  -> Virtual Machine Simulator (Executes compiled target instructions)
```

---

## Running & Verifying (Windows / PowerShell)

Open PowerShell in the `Project/phoenixCompiler` directory before running the commands below.

### 1. Run a `.phoenix` Program Directly
Compile and execute a `.phoenix` file in one step with `--run`:
```powershell
.\build\phoenix_compiler.exe examples\complete_demo.phoenix --run
```

Other examples you can run:
```powershell
.\build\phoenix_compiler.exe examples\basic.phoenix --run
.\build\phoenix_compiler.exe examples\conditions.phoenix --run
.\build\phoenix_compiler.exe examples\loops.phoenix --run
.\build\phoenix_compiler.exe examples\functions.phoenix --run
.\build\phoenix_compiler.exe examples\arrays.phoenix --run   # Prompts for INPUT
```

### 2. Run in Interactive Menu Mode
Launch the compiler without arguments to inspect each phase step-by-step:
```powershell
.\build\phoenix_compiler.exe
```
- Choose `1` and enter a file path (e.g., `examples/complete_demo.phoenix`) to compile.
- Choose `2`–`6` to view **Tokens**, **AST / Symbol Table / DAG**, **Intermediate Code (TAC)**, **Optimized Code**, or **Target Code**.
- Choose `7` to execute the compiled program, or `8` to exit.

### 3. Verify All Compiler Phases (Run Pre-Built Tests)
Run all 6 phase & end-to-end test executables in `build/`:
```powershell
.\build\test_lexer.exe
.\build\test_parser.exe
.\build\test_semantic.exe
.\build\test_tac.exe
.\build\test_optimizer.exe
.\build\test_codegen_vm.exe
```
Each executable reports `[PASS]` for every test case and prints `All Stage <N> ... tests passed!` on success.

### 4. Write & Run Your Own `.phoenix` Program
Create a file (e.g., `test.phoenix`) using `START Phoenix` ... `STOP`:
```phoenix
START Phoenix
TEXT name = "Hamad"
NUM x = 10 + 5
SHOW name
SHOW x
STOP
```
Run it with:
```powershell
.\build\phoenix_compiler.exe test.phoenix --run
```

---

## Rebuilding from Source (MinGW / MSYS2 `g++`)

If you modify any C++ source files, rebuild with `mingw32-make`:
```powershell
mingw32-make compiler
mingw32-make test
```

Individual `mingw32-make` test targets:
- `mingw32-make test_lexer`
- `mingw32-make test_parser`
- `mingw32-make test_semantic`
- `mingw32-make test_tac`
- `mingw32-make test_optimizer`
- `mingw32-make test_codegen_vm`

If `mingw32-make` is not installed, compile directly with `g++`:
```powershell
g++ -std=c++17 -Wall -Wextra -g -Isrc src/lexer/Lexer.cpp src/ast/AST.cpp src/parser/Parser.cpp src/semantic/SymbolTable.cpp src/semantic/SemanticAnalyzer.cpp src/semantic/DAGBuilder.cpp src/intermediate/TACGenerator.cpp src/optimization/Optimizer.cpp src/codegen/CodeGenerator.cpp src/vm/VirtualMachine.cpp src/main.cpp -o build/phoenix_compiler.exe
```

---

## Example Programs (`examples/`)
- `examples/basic.phoenix` — Variables, all 5 data types, `IF-ELSE`, basic function
- `examples/conditions.phoenix` — Nested `IF-ELSE` and `SWITCH-CASE-DEFAULT`
- `examples/loops.phoenix` — `FOR`, `WHILE`, `DO-WHILE`, `BREAK`, `CONTINUE`
- `examples/functions.phoenix` — Global variables, `VOID` functions, function overloading
- `examples/arrays.phoenix` — Array declaration, initialization, indexing, and `INPUT`
- `examples/complete_demo.phoenix` — Full demonstration of all Phoenix features and optimizations

---

## Documentation (`docs/`)
- `docs/LanguageSpecification.md` — Phoenix syntax, keywords, data types, operators, and rules
- `docs/Grammar.md` — Complete BNF grammar, left-recursion elimination, left-factoring, dangling-else resolution
- `docs/CompilerArchitecture.md` — 7-phase architecture and module overview
- `docs/CompilerPhases.md` — Implementation notes mapped directly to the C++ source files
- `docs/ParsingTechniques.md` — FIRST/FOLLOW, LL(1), Operator Precedence, Shift-Reduce, LR(0), SLR(1), CLR(1), LALR(1)
- `docs/Optimization.md` — All optimization passes with examples
- `docs/VivaPreparation.md` — Viva Q&A guide covering every required compiler concept
