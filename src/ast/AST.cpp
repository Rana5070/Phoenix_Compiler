#include "ast/AST.h"

namespace phoenix {

std::string dataTypeToString(DataType type) {
    switch (type) {
        case DataType::NUM:     return "NUM";
        case DataType::FLOAT:   return "FLOAT";
        case DataType::CHAR:    return "CHAR";
        case DataType::TEXT:    return "TEXT";
        case DataType::BOOL:    return "BOOL";
        case DataType::VOID:    return "VOID";
        case DataType::UNKNOWN: return "UNKNOWN";
    }
    return "UNKNOWN";
}

// Helper to print indentation spaces so the AST looks like an indented tree
static void printIndent(std::ostream& out, int indent) {
    for (int i = 0; i < indent; i++) {
        out << "  ";
    }
}

// -------------------- Expression Printers --------------------

void LiteralExpr::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "Literal(" << Lexer::tokenTypeToString(literalType) << ": " << value << ")\n";
}

void VarExpr::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "Var(" << name << ")\n";
}

void ArrayAccessExpr::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "ArrayAccess(" << name << ")\n";
    if (index) {
        index->print(out, indent + 1);
    }
}

void UnaryExpr::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "UnaryOp(" << op << ")\n";
    if (operand) {
        operand->print(out, indent + 1);
    }
}

void BinaryExpr::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "BinaryOp(" << op << ")\n";
    if (left) {
        left->print(out, indent + 1);
    }
    if (right) {
        right->print(out, indent + 1);
    }
}

void CallExpr::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "Call(" << funcName << ")\n";
    for (const auto& arg : args) {
        arg->print(out, indent + 1);
    }
}

// -------------------- Statement Printers --------------------

void BlockStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "Block\n";
    for (const auto& stmt : statements) {
        stmt->print(out, indent + 1);
    }
}

void VarDeclStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "VarDecl(" << dataTypeToString(varType) << " " << name << ")\n";
    if (initializer) {
        initializer->print(out, indent + 1);
    }
}

void ArrayDeclStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "ArrayDecl(" << dataTypeToString(elemType) << " " << name << ")\n";
    if (sizeExpr) {
        printIndent(out, indent + 1);
        out << "Size:\n";
        sizeExpr->print(out, indent + 2);
    }
    if (!initValues.empty()) {
        printIndent(out, indent + 1);
        out << "Initializers:\n";
        for (const auto& val : initValues) {
            val->print(out, indent + 2);
        }
    }
}

void AssignStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "Assign(" << targetName << " " << op << ")\n";
    if (indexExpr) {
        printIndent(out, indent + 1);
        out << "Index:\n";
        indexExpr->print(out, indent + 2);
    }
    if (value) {
        value->print(out, indent + 1);
    }
}

void ExprStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "ExprStmt\n";
    if (expr) {
        expr->print(out, indent + 1);
    }
}

void IfStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "If\n";
    printIndent(out, indent + 1);
    out << "Condition:\n";
    if (condition) {
        condition->print(out, indent + 2);
    }
    printIndent(out, indent + 1);
    out << "Then:\n";
    if (thenBlock) {
        thenBlock->print(out, indent + 2);
    }
    if (elseBranch) {
        printIndent(out, indent + 1);
        out << "Else:\n";
        elseBranch->print(out, indent + 2);
    }
}

void SwitchStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "Switch\n";
    if (expr) {
        expr->print(out, indent + 1);
    }
    for (const auto& c : cases) {
        printIndent(out, indent + 1);
        if (c.isDefault) {
            out << "Default:\n";
        } else {
            out << "Case:\n";
            if (c.caseValue) {
                c.caseValue->print(out, indent + 2);
            }
        }
        for (const auto& stmt : c.statements) {
            stmt->print(out, indent + 2);
        }
    }
}

void ForStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "For\n";
    if (init) {
        printIndent(out, indent + 1);
        out << "Init:\n";
        init->print(out, indent + 2);
    }
    if (condition) {
        printIndent(out, indent + 1);
        out << "Condition:\n";
        condition->print(out, indent + 2);
    }
    if (update) {
        printIndent(out, indent + 1);
        out << "Update:\n";
        update->print(out, indent + 2);
    }
    if (body) {
        printIndent(out, indent + 1);
        out << "Body:\n";
        body->print(out, indent + 2);
    }
}

void WhileStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "While\n";
    if (condition) {
        condition->print(out, indent + 1);
    }
    if (body) {
        body->print(out, indent + 1);
    }
}

void DoWhileStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "DoWhile\n";
    if (body) {
        body->print(out, indent + 1);
    }
    if (condition) {
        printIndent(out, indent + 1);
        out << "Condition:\n";
        condition->print(out, indent + 2);
    }
}

void ReturnStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "Return\n";
    if (value) {
        value->print(out, indent + 1);
    }
}

void BreakStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "Break\n";
}

void ContinueStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "Continue\n";
}

void InputStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "Input(" << targetName << ")\n";
    if (indexExpr) {
        indexExpr->print(out, indent + 1);
    }
}

void ShowStmt::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "Show\n";
    if (expr) {
        expr->print(out, indent + 1);
    }
}

// -------------------- Top-Level Printers --------------------

void FunctionDecl::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "Function(" << dataTypeToString(returnType) << " " << name << "(";
    for (int i = 0; i < (int)params.size(); i++) {
        if (i > 0) out << ", ";
        out << dataTypeToString(params[i].type) << " " << params[i].name;
    }
    out << "))\n";
    if (body) {
        body->print(out, indent + 1);
    }
}

void ProgramNode::print(std::ostream& out, int indent) const {
    printIndent(out, indent);
    out << "Program(Phoenix)\n";

    if (!globalDecls.empty()) {
        printIndent(out, indent + 1);
        out << "GlobalDeclarations:\n";
        for (const auto& decl : globalDecls) {
            decl->print(out, indent + 2);
        }
    }

    if (!functions.empty()) {
        printIndent(out, indent + 1);
        out << "Functions:\n";
        for (const auto& fn : functions) {
            fn->print(out, indent + 2);
        }
    }

    printIndent(out, indent + 1);
    out << "MainStatements:\n";
    for (const auto& stmt : mainStatements) {
        stmt->print(out, indent + 2);
    }
}

} // namespace phoenix
