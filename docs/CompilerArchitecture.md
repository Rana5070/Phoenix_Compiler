# Phoenix Compiler Architecture

## 1. End-to-End Compilation Pipeline

The Phoenix compiler processes a `.phoenix` source file sequentially through seven distinct phases:

```text
  Phoenix Source Code (.phoenix)
           |
           v
  [Phase 2] Lexer (InputBuffer + Scanner)
           |  ---> Token Stream (Token, line, column)
           v
  [Phase 3] Recursive Descent Parser
           |  ---> Abstract Syntax Tree (ProgramNode)
           v
  [Phase 4] Semantic Analyzer + SymbolTable + DAGBuilder
           |  ---> Typed AST + Overloading Resolution + Expression DAG
           v
  [Phase 5] TACGenerator
           |  ---> Three-Address Code (TACInstruction quadruples)
           v
  [Phase 6] Optimizer
           |  ---> Basic Blocks + CFG + Optimized TAC + Explanation Report
           v
  [Phase 7] CodeGenerator
           |  ---> 8-Register Target Code (R0-R7) + Instruction Cost
           v
  [Phase 7] VirtualMachine
              ---> Program Execution Output
```

## 2. Front-End vs Back-End Split
- **Front-End** (Source-language dependent):
  - `Lexer` (`src/lexer/`) — Tokenizes characters into `Token` objects.
  - `Parser` (`src/parser/`) & `AST` (`src/ast/`) — Validates grammar and builds the AST.
  - `SemanticAnalyzer`, `SymbolTable`, `DAGBuilder` (`src/semantic/`) — Enforces scoping, type rules, function/operator overloading, and array checks.
- **Middle-End** (Target-independent IR):
  - `TACGenerator` (`src/intermediate/`) — Lowers the AST into quadruple-based Three-Address Code.
  - `Optimizer` (`src/optimization/`) — Builds Basic Blocks & CFG and runs local, loop, global, DAG, and peephole optimizations.
- **Back-End** (Target-machine dependent):
  - `CodeGenerator` (`src/codegen/`) — Schedules blocks using DAG depths, allocates registers `R0`–`R7`, tracks instruction costs, and emits target instructions.
  - `VirtualMachine` (`src/vm/`) — Simulates the target CPU, register file, global memory, and call stack.

## 3. Folder Structure
- `src/main.cpp` — Interactive terminal menu and CLI runner (`--run`)
- `src/lexer/` — Chunked `InputBuffer` and manual `Lexer`
- `src/ast/` — `ASTNode`, `ExprNode`, `StmtNode`, `FunctionDecl`, `ProgramNode`
- `src/parser/` — Manual Recursive Descent `Parser` with panic-mode recovery
- `src/semantic/` — `SymbolTable`, `SemanticAnalyzer`, `DAGBuilder`
- `src/intermediate/` — `TACGenerator`
- `src/optimization/` — `Optimizer` (`BasicBlock`, CFG, 9 optimization methods)
- `src/codegen/` — `CodeGenerator` (custom ISA, cost calculator, register allocator)
- `src/vm/` — `VirtualMachine`
- `examples/` — Demonstration `.phoenix` programs
- `tests/` — Independent unit & integration test suites for every phase
- `docs/` — Language spec, grammar, parsing theory, optimization guide, and viva prep
