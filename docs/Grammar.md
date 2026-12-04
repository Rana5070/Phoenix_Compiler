# Phoenix Formal Grammar (BNF)

## 1. Complete BNF Grammar
This grammar matches the Recursive Descent Parser in `src/parser/Parser.cpp` and has left recursion eliminated and common prefixes left-factored.

```bnf
<program>         ::= <global_decl>* "START" "Phoenix" <stmt_list> "STOP"

<global_decl>     ::= <func_decl> | <var_decl> | <array_decl>

<func_decl>       ::= "FUNCTION" <ret_type> IDENTIFIER "(" <param_list_opt> ")" <block>
<ret_type>        ::= <data_type> | "VOID"
<data_type>       ::= "NUM" | "FLOAT" | "CHAR" | "TEXT" | "BOOL"
<param_list_opt>  ::= <param> ("," <param>)* | ε
<param>           ::= <data_type> IDENTIFIER

<block>           ::= "{" <stmt_list> "}"
<stmt_list>       ::= <stmt>*

<stmt>            ::= <var_decl>
                    | <array_decl>
                    | <if_stmt>
                    | <switch_stmt>
                    | <for_stmt>
                    | <while_stmt>
                    | <do_while_stmt>
                    | <return_stmt>
                    | "BREAK"
                    | "CONTINUE"
                    | <input_stmt>
                    | <show_stmt>
                    | IDENTIFIER <id_stmt_tail>

<id_stmt_tail>    ::= "(" <arg_list_opt> ")"
                    | "[" <expr> "]" <assign_op> <expr>
                    | <assign_op> <expr>

<assign_op>       ::= "=" | "+=" | "-=" | "*=" | "/="

<var_decl>        ::= <data_type> IDENTIFIER ("=" <expr>)?
<array_decl>      ::= "ARRAY" <data_type> IDENTIFIER "[" <expr>? "]" ("=" "{" <arg_list_opt> "}")?

<if_stmt>         ::= "IF" <expr> <block> ("ELSE" (<if_stmt> | <block>))?
<switch_stmt>     ::= "SWITCH" <expr> "{" <case_clause>* <default_clause>? "}"
<case_clause>     ::= "CASE" <case_literal> ":" <stmt>*
<default_clause>  ::= "DEFAULT" ":" <stmt>*
<case_literal>    ::= "-"? (NUM_LIT | FLOAT_LIT) | CHAR_LIT | TEXT_LIT | "TRUE" | "FALSE"

<for_stmt>        ::= "FOR" "(" <for_init> ";" <expr>? ";" <for_update> ")" <block>
<for_init>        ::= <var_decl> | IDENTIFIER <assign_op> <expr> | ε
<for_update>      ::= IDENTIFIER ("[" <expr> "]")? <assign_op> <expr> | ε

<while_stmt>      ::= "WHILE" <expr> <block>
<do_while_stmt>   ::= "DO" <block> "WHILE" <expr>
<return_stmt>     ::= "RETURN" <expr>?
<input_stmt>      ::= "INPUT" IDENTIFIER ("[" <expr> "]")?
<show_stmt>       ::= "SHOW" <expr>

<expr>            ::= <or_expr>
<or_expr>         ::= <and_expr> ("OR" <and_expr>)*
<and_expr>        ::= <eq_expr> ("AND" <eq_expr>)*
<eq_expr>         ::= <rel_expr> (("==" | "!=") <rel_expr>)*
<rel_expr>        ::= <add_expr> (("<" | ">" | "<=" | ">=") <add_expr>)*
<add_expr>        ::= <mul_expr> (("+" | "-") <mul_expr>)*
<mul_expr>        ::= <unary_expr> (("*" | "/" | "%") <unary_expr>)*
<unary_expr>      ::= ("NOT" | "-" | "+") <unary_expr> | <primary>
<primary>         ::= NUM_LIT | FLOAT_LIT | CHAR_LIT | TEXT_LIT | "TRUE" | "FALSE"
                    | "(" <expr> ")"
                    | IDENTIFIER ("(" <arg_list_opt> ")" | "[" <expr> "]")?
<arg_list_opt>    ::= <expr> ("," <expr>)* | ε
```

## 2. Left Recursion Elimination & Left Factoring
- **Left Recursion Elimination**: An expression rule like `E -> E + T | T` would cause infinite recursion in Recursive Descent. We rewrote all binary expression levels iteratively (`parseAdditive()`, `parseMultiplicative()`, etc.) using `while` loops so left-associativity is preserved without left recursion.
- **Left Factoring**: Variable assignments (`x = 5`), array assignments (`x[0] = 5`), and function call statements (`x(1, 2)`) all start with `IDENTIFIER`. We factored them into `parseIdentifierStatement()`, which reads `IDENTIFIER` once and branches on `(`, `[`, or an assignment operator.

## 3. Dangling-Else Resolution
Because both `IF` and `ELSE` require `{ ... }` blocks in Phoenix (`parseBlock()`), there is no dangling-else ambiguity: an `ELSE` always pairs cleanly with the preceding `IF` block, and `ELSE IF` chains naturally through `elseBranch`.
