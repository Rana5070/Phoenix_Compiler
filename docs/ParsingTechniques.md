# Parsing Techniques & Grammar Transformations

> **Important Note on Implementation**: Our actual Phoenix compiler (`src/parser/Parser.cpp`) uses a **manually implemented Recursive Descent Parser** (top-down predictive parsing). The bottom-up and table-driven techniques below (`LL(1)`, `LR(0)`, `SLR(1)`, `CLR(1)`, `LALR(1)`, Operator Precedence, Shift-Reduce) are demonstrated here on representative subsets of Phoenix's grammar to fulfill Phase 3 academic requirements.

---

## 1. Left Recursion Elimination
A grammar is left-recursive if `A -> A α | β`. Recursive Descent loops infinitely on left recursion.

**Before (Left-Recursive Phoenix Arithmetic):**
```text
E -> E + T | T
T -> T * F | F
F -> ( E ) | id
```
**After (Right-Recursive / Iterative Form):**
```text
E  -> T E'
E' -> + T E' | ε
T  -> F T'
T' -> * F T' | ε
F  -> ( E ) | id
```
In `Parser.cpp`, `parseAdditive()` and `parseMultiplicative()` implement `E'` and `T'` using `while` loops, keeping `+` and `*` left-associative.

---

## 2. Left Factoring
When two productions share a common prefix, lookahead `1` cannot decide which branch to take.

**Before (Ambiguous Statement Prefix in Phoenix):**
```text
S -> id = Expr
   | id [ Expr ] = Expr
   | id ( ArgList )
```
**After (Left-Factored, as implemented in `parseIdentifierStatement()`):**
```text
S     -> id STail
STail -> = Expr
       | [ Expr ] = Expr
       | ( ArgList )
```

---

## 3. Dangling-Else Problem
In C-like languages without mandatory braces, `IF c1 IF c2 s1 ELSE s2` is ambiguous because `ELSE` could attach to `IF c1` or `IF c2`.

**How Phoenix Resolves It:**
Phoenix requires `{ ... }` blocks around both `IF` and `ELSE` bodies:
```text
IfStmt -> IF Expr { StmtList } ( ELSE ( IfStmt | { StmtList } ) )?
```
Because `{` and `}` explicitly delimit each branch, `ELSE` always binds unambiguously to the preceding `IF`.

---

## 4. FIRST and FOLLOW Sets & LL(1) Parsing Table
Using our left-recursion-eliminated arithmetic grammar:
```text
E  -> T E'
E' -> + T E' | ε
T  -> F T'
T' -> * F T' | ε
F  -> ( E ) | id
```

### FIRST and FOLLOW Sets
| Non-Terminal | FIRST | FOLLOW |
|---|---|---|
| `E` | `{ (, id }` | `{ $, ) }` |
| `E'` | `{ +, ε }` | `{ $, ) }` |
| `T` | `{ (, id }` | `{ +, $, ) }` |
| `T'` | `{ *, ε }` | `{ +, $, ) }` |
| `F` | `{ (, id }` | `{ *, +, $, ) }` |

### LL(1) Parsing Table
| Non-Terminal | `id` | `+` | `*` | `(` | `)` | `$` |
|---|---|---|---|---|---|---|
| `E` | `E -> T E'` | | | `E -> T E'` | | |
| `E'` | | `E' -> + T E'` | | | `E' -> ε` | `E' -> ε` |
| `T` | `T -> F T'` | | | `T -> F T'` | | |
| `T'` | | `T' -> ε` | `T' -> * F T'` | | `T' -> ε` | `T' -> ε` |
| `F` | `F -> id` | | | `F -> ( E )` | | |

Every cell contains at most **one** production, proving this grammar is **LL(1)**.

---

## 5. Operator Precedence Parsing
For binary expressions in Phoenix (`OR`, `AND`, `==`, `<`, `+`, `*`), operator precedence defines `<·` (yields precedence), `=·` (equal precedence), and `·>` (takes precedence):

| Token | `+` | `*` | `id` | `(` | `)` | `$` |
|---|---|---|---|---|---|---|
| `+` | `·>` | `<·` | `<·` | `<·` | `·>` | `·>` |
| `*` | `·>` | `·>` | `<·` | `<·` | `·>` | `·>` |
| `id` | `·>` | `·>` | err | err | `·>` | `·>` |
| `(` | `<·` | `<·` | `<·` | `<·` | `=·` | err |
| `)` | `·>` | `·>` | err | err | `·>` | `·>` |
| `$` | `<·` | `<·` | `<·` | `<·` | err | acc |

---

## 6. Bottom-Up Shift-Reduce Parsing Trace
Input: `id + id * id $` using `E -> E + T | T`, `T -> T * F | F`, `F -> id`:

| Stack | Input | Action |
|---|---|---|
| `$` | `id + id * id $` | Shift `id` |
| `$ id` | `+ id * id $` | Reduce `F -> id`, then `T -> F`, `E -> T` |
| `$ E` | `+ id * id $` | Shift `+` |
| `$ E +` | `id * id $` | Shift `id` |
| `$ E + id` | `* id $` | Reduce `F -> id`, `T -> F` |
| `$ E + T` | `* id $` | Shift `*` |
| `$ E + T *` | `id $` | Shift `id` |
| `$ E + T * id` | `$` | Reduce `F -> id` |
| `$ E + T * F` | `$` | Reduce `T -> T * F` |
| `$ E + T` | `$` | Reduce `E -> E + T` |
| `$ E` | `$` | **Accept** |

---

## 7. LR(0), SLR(1), CLR(1), and LALR(1) Parsing
Demonstrated on a small assignment/value subset from Phoenix (`NUM x = y` / `x = y`):
```text
(0) S' -> S
(1) S  -> L = R
(2) S  -> R
(3) L  -> * R
(4) L  -> id
(5) R  -> L
```

### LR(0) Canonical Item Sets (Selected States)
- **I0**: `S' -> .S`, `S -> .L=R`, `S -> .R`, `L -> .*R`, `L -> .id`, `R -> .L`
- **I1**: `S' -> S.` (Accept on `$`)
- **I2**: `S -> L.=R`, `R -> L.` *(LR(0) has a shift/reduce conflict here on `=`, because LR(0) reduces `R -> L` blindly without lookahead!)*
- **I3**: `S -> R.`
- **I4**: `L -> *.R`, `R -> .L`, `L -> .*R`, `L -> .id`
- **I5**: `L -> id.`
- **I6**: `S -> L=.R`, `R -> .L`, `L -> .*R`, `L -> .id`
- **I7**: `L -> *R.`
- **I8**: `R -> L.`
- **I9**: `S -> L=R.`

### SLR(1) Resolution & Table
- `FOLLOW(R) = { $ }` (since `=` never follows `R`).
- In state **I2**, shift `=` goes to **I6**, while reduce `R -> L` (rule 5) is placed **only** under `$`! Thus `SLR(1)` resolves the conflict:

| State | `id` | `*` | `=` | `$` | `S` | `L` | `R` |
|---|---|---|---|---|---|---|---|
| 0 | s5 | s4 | | | 1 | 2 | 3 |
| 1 | | | | acc | | | |
| 2 | | | s6 | r5 | | | |
| 3 | | | | r2 | | | |
| 4 | s5 | s4 | | | | 8 | 7 |
| 5 | | | r4 | r4 | | | |
| 6 | s5 | s4 | | | | 8 | 9 |
| 7 | | | r3 | r3 | | | |
| 8 | | | | r5 | | | |
| 9 | | | | r1 | | | |

### How CLR(1) and LALR(1) Differ
- **LR(0)**: Uses no lookahead when deciding reductions (smallest tables, weakest power).
- **SLR(1)**: Uses `FOLLOW(A)` for reductions. Fails if a state only needs reduction on a subset of `FOLLOW(A)`.
- **CLR(1) (Canonical LR)**: Tracks exact 1-token lookahead inside every LR(1) item `[A -> α.β, a]`, e.g., `[R -> L., $]` vs `[L -> id., =]`. Most powerful, but creates more states.
- **LALR(1)**: Merges CLR(1) states that share identical LR(0) cores (`[A -> α.β]`) by taking the union of their lookahead sets. Has the same number of states as `SLR(1)` while retaining nearly all the power of `CLR(1)` (used by YACC/Bison).
