# Code Optimization Guide (`Optimizer.cpp`)

Phase 6 (`src/optimization/Optimizer.cpp`) transforms Three-Address Code (TAC) through iterative passes until no further changes occur, preserving program behavior while reducing instruction count and target execution cost.

---

## 1. Basic Block Identification & Control Flow Graph (CFG)
`Optimizer::buildCFG()` scans TAC for **leaders**:
- The first instruction (`index 0`)
- Any `LABEL` or `FUNC_BEGIN`
- Any instruction immediately following `GOTO`, `IF_FALSE`, `IF_TRUE`, `RET`, `HALT`, or `FUNC_END`

Each basic block connects to its successors via branch target labels and sequential fall-through edges.

## 2. Constant Folding (`runConstantFolding`)
Evaluates operations whose operands are compile-time constants:
- Before: `t1 = 2 + 3` -> After: `t1 = 5`
- Before: `IF_FALSE FALSE GOTO L_else1` -> After: `GOTO L_else1`
- Before: `IF_FALSE TRUE GOTO L_else1` -> Removed (`NOP` stripped)

## 3. Constant Propagation (`runConstantPropagation`)
Within each basic block, replaces variable reads with their latest known constant value (while invalidating globals whenever `CALL` runs):
- Before: `a = 10`, `b = 20`, `t1 = a + b` -> After: `t1 = 10 + 20` (folded to `30`).

## 4. DAG-Based Optimization & Common Subexpression Elimination (`runDAGAndCSE`)
Within each basic block, variables carry version numbers (`a#0`, `a#1`, ...). If the same operator and operand versions were already computed into a variable/temporary, the second computation is replaced by a simple assignment:
- Before: `t1 = x + y`, ..., `t3 = x + y` -> After: `t3 = t1` (also detects commutative equivalents like `y + x`).

## 5. Copy Propagation (`runCopyPropagation`)
Replaces reads of copied variables (`x = y`) with the original source `y` until either variable is modified:
- Before: `result = t1`, `PRINT result` -> After: `PRINT t1`.

## 6. Loop Optimization (`runLoopOptimization`)
Detects backward jumps (`GOTO L_for_cond` or `IF_TRUE ... GOTO L_do`) and performs **Loop-Invariant Code Motion (LICM)**. Pure temporary expressions whose operands never change inside the loop are moved just before the loop header:
- Before: `(a * b) + i` inside a `FOR` loop -> `a * b` is computed **once** before `L_for_cond`, leaving only `t1 + i` inside the loop.

## 7. Global Optimization (`runGlobalOptimization`)
1. **Unreachable Block Elimination**: Runs BFS on the CFG from `block 0`, `FUNC_BEGIN`, and `MAIN`, removing dead blocks (such as skipped `IF FALSE { ... }` bodies).
2. **Global Liveness Analysis & DCE**: Iteratively computes `IN[B]` and `OUT[B]` sets across the CFG and deletes pure local/temporary assignments whose targets are never live afterward.

## 8. Dead Code Elimination (`runDeadCodeElimination`)
Removes unreferenced `LABEL` instructions left behind after constant branch folding and unreachable block removal.

## 9. Machine-Dependent Optimization (`runMachineDependentOptimization`)
Applies peephole improvements tailored for our target machine:
- **Algebraic identities**: `x + 0 -> x`, `x - 0 -> x`, `x * 1 -> x`, `x / 1 -> x`, `x * 0 -> 0`, `x - x -> 0`
- **Strength reduction**: `x * 2 -> x + x` (replaces a cost-3 `MUL` with a cost-1 `ADD`)
- **Temporary coalescing**: `t1 = a + b; res = t1` -> `res = a + b`
- **Jump & self-copy cleanup**: Removes `x = x` and `GOTO L` when `L:` is the very next line.
