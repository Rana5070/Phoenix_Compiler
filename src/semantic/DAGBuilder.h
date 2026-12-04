#ifndef PHOENIX_DAG_BUILDER_H
#define PHOENIX_DAG_BUILDER_H

#include "ast/AST.h"

#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

namespace phoenix {

// One node inside an expression Directed Acyclic Graph (DAG).
// Unlike an AST, identical subexpressions share the same node ID.
struct DAGNode {
    int id;
    std::string op;      // Operator ("+", "==", "NOT") or "LEAF"
    std::string label;   // Variable/literal name for leaves
    int leftId;          // -1 if unused
    int rightId;         // -1 if unused
    std::vector<std::string> attachedNames; // Variables assigned this value
};

// Builds a value-numbered DAG from AST expressions and assignments
class DAGBuilder {
public:
    void clear();

    // Adds an expression to the DAG and returns its shared node ID
    int buildFromExpr(const ExprNode* expr);

    // Adds all top-level/main expression statements in a program to demonstrate sharing
    void buildFromProgram(const ProgramNode& program);

    const std::vector<DAGNode>& getNodes() const { return nodes; }
    void print(std::ostream& out = std::cout) const;

private:
    std::vector<DAGNode> nodes;
    // Maps a node signature like "+(0,1)" or "LEAF:a" to its existing node ID
    std::unordered_map<std::string, int> valueTable;

    int getOrCreateLeaf(const std::string& label);
    int getOrCreateOp(const std::string& op, int leftId, int rightId);
};

} // namespace phoenix

#endif // PHOENIX_DAG_BUILDER_H
