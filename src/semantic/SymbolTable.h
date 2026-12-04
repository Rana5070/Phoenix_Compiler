#ifndef PHOENIX_SYMBOL_TABLE_H
#define PHOENIX_SYMBOL_TABLE_H

#include "ast/AST.h"

#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

namespace phoenix {

// Represents one variable or array stored in a scope
struct Symbol {
    std::string name;
    DataType type;
    bool isArray;
    int arraySize; // -1 if size is not known at compile time
    int scopeLevel;
    std::string scopeName;
    int line;
    int column;
};

// Represents one function signature (supports function overloading)
struct FunctionSymbol {
    std::string name;
    std::string mangledName; // Unique name like "add__NUM_NUM"
    DataType returnType;
    std::vector<DataType> paramTypes;
    int line;
    int column;
};

// Manages nested scopes (global, functions, main, loops, if/else blocks)
class SymbolTable {
public:
    SymbolTable();

    void clear();

    // Scope stack operations
    void enterScope(const std::string& scopeName);
    void exitScope();
    int currentScopeLevel() const;

    // Variable / array operations
    bool declareSymbol(const Symbol& sym);
    Symbol* lookupSymbol(const std::string& name);
    Symbol* lookupCurrentScope(const std::string& name);

    // Function overloading operations
    static std::string makeMangledName(const std::string& name,
                                       const std::vector<DataType>& paramTypes);
    bool declareFunction(const FunctionSymbol& fn);
    std::vector<FunctionSymbol> getOverloads(const std::string& name) const;

    // Read-only access to all recorded symbols and functions for printing/debugging
    const std::vector<Symbol>& getAllRecordedSymbols() const { return recordedSymbols; }
    const std::vector<FunctionSymbol>& getAllFunctions() const { return recordedFunctions; }
    void print(std::ostream& out = std::cout) const;

private:
    struct Scope {
        std::string name;
        int level;
        std::unordered_map<std::string, Symbol> symbols;
    };

    std::vector<Scope> scopeStack;
    std::unordered_map<std::string, std::vector<FunctionSymbol>> functions;

    // Kept separately so we can still display the full table after scopes exit
    std::vector<Symbol> recordedSymbols;
    std::vector<FunctionSymbol> recordedFunctions;
};

} // namespace phoenix

#endif // PHOENIX_SYMBOL_TABLE_H
