# Phoenix Language Specification

## 1. Overview and Purpose
**Phoenix** is a statically typed, imperative programming language designed for the **CS 4031 Compiler Construction** semester project at FAST NUCES. Its syntax is designed to be clean, readable, and easy to parse using a manually written Recursive Descent Parser.

## 2. Program Structure
- Optional global variable, array, and `FUNCTION` declarations appear **above** `START Phoenix`.
- The main executable entry point begins with `START Phoenix` and ends with `STOP`.
- Single-line comments begin with `//` and extend to the end of the line.
- Statements end with a newline (or an optional semicolon `;`). Inside `FOR (...)`, semicolons separate the initializer, condition, and update clauses.

```phoenix
// Function definition above START Phoenix
FUNCTION NUM add(NUM a, NUM b) {
    RETURN a + b
}

START Phoenix
NUM x = 10
NUM y = 20
SHOW add(x, y)
STOP
```

## 3. Keywords and Reserved Words
Keywords are case-sensitive:

| Category | Keywords |
|---|---|
| Program Structure | `START`, `Phoenix`, `STOP` |
| Data Types | `NUM`, `FLOAT`, `CHAR`, `TEXT`, `BOOL`, `VOID`, `ARRAY` |
| Functions | `FUNCTION`, `RETURN` |
| Conditionals & Selection | `IF`, `ELSE`, `SWITCH`, `CASE`, `DEFAULT` |
| Loops & Jumps | `FOR`, `WHILE`, `DO`, `BREAK`, `CONTINUE` |
| Input / Output | `INPUT`, `SHOW` |
| Logical Operators | `AND`, `OR`, `NOT` |
| Boolean Literals | `TRUE`, `FALSE` |

## 4. Identifiers and Naming Conventions
- Identifiers must start with a letter (`a-z`, `A-Z`) or underscore (`_`), followed by zero or more letters, digits (`0-9`), or underscores.
- Regular expression: `[a-zA-Z_][a-zA-Z0-9_]*`
- Reserved keywords cannot be used as identifiers.
- Identifiers are case-sensitive (`Phoenix` is a keyword, whereas `phoenix` is an identifier).

## 5. Data Types
| Type | Meaning | Example |
|---|---|---|
| `NUM` | Signed integer | `NUM age = 20` |
| `FLOAT` | Floating-point number | `FLOAT price = 25.50` |
| `CHAR` | Single character | `CHAR grade = 'A'` |
| `TEXT` | String of characters | `TEXT name = "Hamad"` |
| `BOOL` | Boolean (`TRUE` / `FALSE`) | `BOOL passed = TRUE` |
| `VOID` | No return value (functions only) | `FUNCTION VOID greet()` |

## 6. Operators, Precedence, and Associativity
| Precedence (High -> Low) | Operators | Associativity |
|---|---|---|
| 1 | `(...)`, `[...]`, `func(...)` | Left-to-Right |
| 2 | Unary `+`, `-`, `NOT` | Right-to-Left |
| 3 | `*`, `/`, `%` | Left-to-Right |
| 4 | `+`, `-` | Left-to-Right |
| 5 | `<`, `<=`, `>`, `>=` | Left-to-Right |
| 6 | `==`, `!=` | Left-to-Right |
| 7 | `AND` | Left-to-Right |
| 8 | `OR` | Left-to-Right |
| 9 | `=`, `+=`, `-=`, `*=`, `/=` | Right-to-Left |

### Overloading and Conversion Rules (Design Spec)
- **Operator Overloading**: Arithmetic operators (`+`, `-`, `*`, `/`) work on `NUM` and `FLOAT`; `+` also concatenates `TEXT`; `==` and `!=` support all primitive types.
- **Function Overloading**: Multiple `FUNCTION` definitions may share a name as long as their parameter lists differ (number or types of parameters).
- **Implicit Widening**: `NUM` widens implicitly to `FLOAT` in mixed expressions and assignments. Narrowing (`FLOAT` to `NUM`) is rejected as a semantic error.

## 7. Formal Grammar (BNF) & Chomsky Classification
```bnf
<program>       ::= <global_decl>* "START" "Phoenix" <stmt_list> "STOP"
<global_decl>   ::= <func_decl> | <var_decl> | <array_decl>
<func_decl>     ::= "FUNCTION" <ret_type> ID "(" <param_list_opt> ")" <block>
<ret_type>      ::= <data_type> | "VOID"
<data_type>     ::= "NUM" | "FLOAT" | "CHAR" | "TEXT" | "BOOL"
```
(Full expression and statement productions are documented in `docs/Grammar.md` in Stage 3.)

- **Chomsky Hierarchy**:
  - **Lexical structure** belongs to **Type-3 (Regular Languages)**, recognized by finite state machines in `Lexer`.
  - **Syntactic structure** belongs to **Type-2 (Context-Free Languages)**, defined by the BNF grammar and parsed by our Recursive Descent Parser.
  - **Semantic constraints** (variable declaration before use, type compatibility, array bounds) are context-sensitive (**Type-1**) and enforced in Semantic Analysis.
