#include "semantic/DAGBuilder.h"

namespace phoenix {

void DAGBuilder::clear() {
    nodes.clear();
    valueTable.clear();
}

int DAGBuilder::getOrCreateLeaf(const std::string& label) {
    std::string key = "LEAF:" + label;
    auto it = valueTable.find(key);
    if (it != valueTable.end()) {
        return it->second;
    }

    int id = (int)nodes.size();
    nodes.push_back({id, "LEAF", label, -1, -1, {}});
    valueTable[key] = id;
    return id;
}

int DAGBuilder::getOrCreateOp(const std::string& op, int leftId, int rightId) {
    // Same operator with the same child IDs reuses the existing DAG node
    std::string key = op + "(" + std::to_string(leftId) + "," + std::to_string(rightId) + ")";
    auto it = valueTable.find(key);
    if (it != valueTable.end()) {
        return it->second;
    }

    // Also reuse commutative operators (+, *, ==, !=) when operands are swapped
    if (op == "+" || op == "*" || op == "==" || op == "!=") {
        std::string swappedKey = op + "(" + std::to_string(rightId) + "," + std::to_string(leftId) + ")";
        auto itSwap = valueTable.find(swappedKey);
        if (itSwap != valueTable.end()) {
            return itSwap->second;
        }
    }

    int id = (int)nodes.size();
    nodes.push_back({id, op, op, leftId, rightId, {}});
    valueTable[key] = id;
    return id;
}

int DAGBuilder::buildFromExpr(const ExprNode* expr) {
    if (!expr) {
        return -1;
    }

    if (auto* lit = dynamic_cast<const LiteralExpr*>(expr)) {
        return getOrCreateLeaf(lit->value);
    }
    if (auto* var = dynamic_cast<const VarExpr*>(expr)) {
        return getOrCreateLeaf(var->name);
    }
    if (auto* arr = dynamic_cast<const ArrayAccessExpr*>(expr)) {
        int idxId = buildFromExpr(arr->index.get());
        int arrId = getOrCreateLeaf(arr->name);
        return getOrCreateOp("[]", arrId, idxId);
    }
    if (auto* un = dynamic_cast<const UnaryExpr*>(expr)) {
        int childId = buildFromExpr(un->operand.get());
        return getOrCreateOp("UNARY_" + un->op, childId, -1);
    }
    if (auto* bin = dynamic_cast<const BinaryExpr*>(expr)) {
        int leftId = buildFromExpr(bin->left.get());
        int rightId = buildFromExpr(bin->right.get());
        return getOrCreateOp(bin->op, leftId, rightId);
    }
    if (auto* call = dynamic_cast<const CallExpr*>(expr)) {
        // Calls may have side effects, so create a unique node label
        std::string label = call->funcName + "(...)#" + std::to_string(nodes.size());
        return getOrCreateLeaf(label);
    }

    return -1;
}

void DAGBuilder::buildFromProgram(const ProgramNode& program) {
    clear();

    auto processStmt = [this](const StmtNode* stmt) {
        if (auto* decl = dynamic_cast<const VarDeclStmt*>(stmt)) {
            if (decl->initializer) {
                int id = buildFromExpr(decl->initializer.get());
                if (id >= 0) {
                    nodes[id].attachedNames.push_back(decl->name);
                }
            }
        } else if (auto* assign = dynamic_cast<const AssignStmt*>(stmt)) {
            if (!assign->indexExpr && assign->op == "=" && assign->value) {
                int id = buildFromExpr(assign->value.get());
                if (id >= 0) {
                    nodes[id].attachedNames.push_back(assign->targetName);
                }
            }
        } else if (auto* show = dynamic_cast<const ShowStmt*>(stmt)) {
            buildFromExpr(show->expr.get());
        }
    };

    for (const auto& decl : program.globalDecls) {
        processStmt(decl.get());
    }
    for (const auto& stmt : program.mainStatements) {
        processStmt(stmt.get());
    }
}

void DAGBuilder::print(std::ostream& out) const {
    out << "Expression DAG (" << nodes.size() << " nodes):\n";
    for (const DAGNode& n : nodes) {
        out << "  Node #" << n.id << ": ";
        if (n.op == "LEAF") {
            out << "LEAF(" << n.label << ")";
        } else if (n.rightId == -1) {
            out << n.op << "(#" << n.leftId << ")";
        } else {
            out << n.op << "(#" << n.leftId << ", #" << n.rightId << ")";
        }
        if (!n.attachedNames.empty()) {
            out << "  [vars: ";
            for (int i = 0; i < (int)n.attachedNames.size(); i++) {
                if (i > 0) out << ", ";
                out << n.attachedNames[i];
            }
            out << "]";
        }
        out << "\n";
    }
}

} // namespace phoenix
