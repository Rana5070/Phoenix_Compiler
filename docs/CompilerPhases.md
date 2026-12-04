# Compiler Phases — Implementation Notes

*(This document grows as each stage is implemented so it always matches the actual source code.)*

## Phase 1: Language Specification & Grammar Design
- Defined Phoenix keywords, types (`NUM`, `FLOAT`, `CHAR`, `TEXT`, `BOOL`, `VOID`), operators, function-above-`START Phoenix` layout, function overloading, and operator overloading rules in `docs/LanguageSpecification.md`.

## Phase 2: Lexical Analysis (`src/lexer/Lexer.h`, `src/lexer/Lexer.cpp`)

### Regular Expressions for Tokens
- **Identifier**: `[a-zA-Z_][a-zA-Z0-9_]*` (checked against the `keywords_` hash map)
- **Integer (`NUM_LIT`)**: `[0-9]+`
- **Float (`FLOAT_LIT`)**: `[0-9]+\.[0-9]+`
- **String (`TEXT_LIT`)**: `"([^"\\\n]|\\.)*"`
- **Character (`CHAR_LIT`)**: `'([^'\\\n]|\\.)'`
- **Comment**: `//[^\n]*` (skipped by `skipWhitespaceAndComments()`)

### Finite State Machine (Token Recognition Flow)
1. **Start State**: `skipSpacesAndComments()` skips spaces, tabs, `\r`, and `//` comments.
2. **Branch on First Character**:
   - `\n` -> `addNewlineToken()` emits `NEWLINE` (coalesced so consecutive blank/comment lines produce one `NEWLINE`).
   - `[a-zA-Z_]` -> `readIdentifierOrKeyword()` reads `[a-zA-Z0-9_]` and checks `keywords`; returns a keyword token or `IDENTIFIER`.
   - `[0-9]` -> `readNumber()` reads digits; if `.` followed by digit -> reads fractional digits -> `FLOAT_LIT` (reports error on trailing `.`, multiple `.`, or trailing letters like `123abc`).
   - `"` -> `readString()` reads until closing `"` handling escapes (`\n`, `\t`, `\r`, `\\`, `\"`); reports error if `\n` or EOF appears first.
   - `'` -> `readChar()` reads one character or escape sequence followed by `'`; reports error on empty, multi-character, or unterminated literals.
   - Operator/Delimiter character -> `readOperatorOrDelimiter()` uses 1-character lookahead (`peek()`) for two-character operators (`+=`, `-=`, `*=`, `/=`, `>=`, `<=`, `==`, `!=`).

### Input Buffering
`InputBuffer` reads characters in fixed `4096`-byte chunks (`InputBuffer::BUFFER_SIZE`) via `loadMore()` rather than one byte per read call, exposing `peek()`, `peekNext()`, and `advance()` while maintaining accurate `line` and `column` counters.

### Error Handling
Invalid characters, lone `!`, unterminated strings/chars, empty/multi-character literals, and malformed numbers call `reportError()` with line and column numbers, emit an `INVALID` token, and continue scanning so multiple errors can be reported in a single pass.

## Phase 3: Syntax Analysis & AST (`src/parser/Parser.h`, `src/parser/Parser.cpp`, `src/ast/AST.h`, `src/ast/AST.cpp`)

### Recursive Descent Parser
- Implements one parsing function per grammar non-terminal (`parseFunctionDecl`, `parseBlock`, `parseStatement`, `parseIfStmt`, `parseSwitchStmt`, `parseForStmt`, `parseWhileStmt`, `parseDoWhileStmt`, etc.).
- Expressions are stratified into `parseOr` -> `parseAnd` -> `parseEquality` -> `parseRelational` -> `parseAdditive` -> `parseMultiplicative` -> `parseUnary` -> `parsePrimary` to enforce exact operator precedence and left-associativity.
- Uses panic-mode error recovery (`synchronize()`) after syntax errors to skip to the next statement or block boundary and continue checking the rest of the file.

### Abstract Syntax Tree (AST)
- `ProgramNode` holds global variable/array declarations, `FunctionDecl` definitions, and `mainStatements`.
- Every node inherits from `ASTNode` (with `line`, `column`, and `print()`) and uses `std::unique_ptr` for automatic memory management.

## Phase 4: Syntax-Directed Translation & Semantic Analysis (`src/semantic/`)

### Symbol Table & Scope Management (`SymbolTable.h`, `SymbolTable.cpp`)
- Maintains a stack of lexical scopes (`global`, `func:<name>`, `main`, `if`, `else`, `for`, `while`, `do_while`, `switch`).
- Variables and arrays are declared in the current top scope (`declareSymbol`) and resolved from innermost to outermost scope (`lookupSymbol`).
- Function overloading is supported by storing multiple `FunctionSymbol` entries per name and generating unique mangled names (e.g., `add__NUM_NUM` vs `add__FLOAT_FLOAT`).

### Syntax-Directed Translation & Attribute Evaluation (`SemanticAnalyzer.h`, `SemanticAnalyzer.cpp`)
- **S-attributed (Synthesized)**: `analyzeExpression()` computes `expr.inferredType` bottom-up from literals and identifiers up through unary, binary, and call nodes.
- **L-attributed (Inherited)**: Context attributes (`insideFunction`, `currentReturnType`, `loopDepth`, `switchDepth`, and enclosing symbol scopes) flow top-down into nested statements.
- **Type Equivalence & Conversion**: Exact equality for primitive types (`areEquivalent`) plus safe implicit widening from `NUM` to `FLOAT` (`canAssign`).
- **Operator & Function Overloading**: `+` works on `NUM`, `FLOAT`, and `TEXT`; relational/equality operators check compatible types; `analyzeCall()` prefers exact matches before widened matches.
- **Validation Checks**: Undeclared/redeclared variables, missing returns in non-`VOID` functions, invalid `BREAK`/`CONTINUE`, `SWITCH` case type/duplicate checks, and compile-time array bounds checking.

### Expression DAG (`DAGBuilder.h`, `DAGBuilder.cpp`)
- Uses value numbering (`valueTable`) so identical subexpressions (including commutative pairs like `a + b` and `b + a`) share a single `DAGNode`.

## Phase 5: Intermediate Code Generation (`src/intermediate/TACGenerator.h`, `src/intermediate/TACGenerator.cpp`)

### Quadruple Representation (`TACInstruction`)
- Every instruction is stored as `(op, arg1, arg2, result)` with optional `dataType` metadata and a `toString()` formatter.
- Temporary variables (`t1`, `t2`, ...) hold intermediate expression results, while labels (`L_else1`, `L_while2`, `MAIN`, etc.) mark jump targets.

### Supported Constructs
- **Program Layout**: Global declarations execute first, then `GOTO MAIN` jumps past `FUNC_BEGIN ... FUNC_END` blocks to `LABEL MAIN`, ending with `HALT`.
- **Variables & Arrays**: `=`, `ALLOC`, `ARR_LOAD`, `ARR_STORE`, plus compound assignments (`+=`, `-=`, `*=`, `/=`).
- **Control Flow**: `IF`/`ELSE`, `SWITCH`/`CASE`/`DEFAULT` dispatch comparisons, `FOR`, `WHILE`, `DO-WHILE`, and `BREAK`/`CONTINUE` label stacks.
- **Functions**: Evaluates all arguments before emitting `PARAM` instructions, calls the semantic-resolved mangled name (`CALL`), and handles `PARAM_DEF` and `RET`.

## Phase 6: Code Optimization (`src/optimization/Optimizer.h`, `src/optimization/Optimizer.cpp`)

All optimization passes run iteratively over the TAC representation until a fixed point is reached, recording every transformation for comparison:
1. **Basic Block Identification & CFG Construction (`buildCFG`)**: Uses the leader algorithm and links blocks via `GOTO`, conditional branch, and sequential fall-through edges.
2. **Constant Folding (`runConstantFolding`)**: Evaluates constant arithmetic, relational, logical, string concatenation, and constant branch conditions (`IF_FALSE TRUE` / `IF_FALSE FALSE`).
3. **Constant Propagation (`runConstantPropagation`)**: Substitutes known constant values within basic blocks (invalidated on reassignment or `CALL` for globals).
4. **DAG-Based Optimization & CSE (`runDAGAndCSE`)**: Tracks variable versions within each block and reuses already-computed expression results (including commutative pairs).
5. **Copy Propagation (`runCopyPropagation`)**: Replaces variable copies (`x = y`) across subsequent reads in a block.
6. **Loop Optimization (`runLoopOptimization`)**: Detects backward-jump loops and performs Loop-Invariant Code Motion (LICM), hoisting pure invariant temporary computations before the loop header.
7. **Global Optimization (`runGlobalOptimization`)**: Eliminates unreachable CFG blocks via BFS from entry roots and performs iterative backward Liveness Analysis (`IN[B]`, `OUT[B]`) to remove globally dead assignments.
8. **Dead Code Elimination (`runDeadCodeElimination`)**: Removes unreferenced labels left behind after branch simplifications.
9. **Machine-Dependent / Peephole Optimization (`runMachineDependentOptimization`)**: Applies algebraic identities (`x + 0`, `x * 1`), strength reduction (`x * 2 -> x + x`), temporary coalescing, self-copy removal, and redundant jump-to-next-label removal.

## Phase 7: Target Code Generation & Virtual Machine (`src/codegen/`, `src/vm/`)

### Target Machine & Cost Model (`CodeGenerator.h`, `CodeGenerator.cpp`)
- **Registers**: 8 general-purpose registers `R0`–`R7`.
- **Instruction Set**: `LOAD`, `STORE`, `MOV`, `ALLOC`, `LOAD_ARR`, `STORE_ARR`, `ADD`, `SUB`, `MUL`, `DIV`, `MOD`, `CMP_*`, `AND`, `OR`, `NOT`, `NEG`, `JMP`, `JZ`, `JNZ`, `PARAM_DEF`, `PARAM`, `CALL`, `RET`, `INPUT`, `INPUT_ARR`, `PRINT`, `HALT`.
- **Instruction Cost**: `1` for ALU/register/immediate load, `2` for memory `LOAD`/`STORE`, branches, calls, and I/O, `3` for `MUL`/`DIV`/`MOD` and array ops.
- **DAG Scheduling & Register Allocation**: `scheduleBlockByDAG()` schedules pure straight-line instructions by dependency DAG depth, while `allocateReg()` and `getRegForRead()` reuse cached registers and spill LRU registers (`STORE`) if all 8 are occupied.

### Virtual Machine Simulator (`VirtualMachine.h`, `VirtualMachine.cpp`)
- Executes `TargetInstruction`s directly using a fetch-decode-execute loop, `R0`–`R7` register file, global variable/array storage, and a `CallFrame` stack supporting recursion and `R0`–`R7` save/restore.
- Performs runtime array bounds checking and division/modulo-by-zero checks cleanly.
