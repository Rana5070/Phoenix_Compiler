#include "semantic/SymbolTable.h"

#include <iomanip>

namespace phoenix {

SymbolTable::SymbolTable() {
    clear();
}

void SymbolTable::clear() {
    scopeStack.clear();
    functions.clear();
    recordedSymbols.clear();
    recordedFunctions.clear();

    // Scope 0 is always the global scope
    enterScope("global");
}

void SymbolTable::enterScope(const std::string& scopeName) {
    int level = (int)scopeStack.size();
    Scope s;
    s.name = scopeName;
    s.level = level;
    scopeStack.push_back(s);
}

void SymbolTable::exitScope() {
    // Keep the global scope (level 0) alive
    if ((int)scopeStack.size() > 1) {
        scopeStack.pop_back();
    }
}

int SymbolTable::currentScopeLevel() const {
    return (int)scopeStack.size() - 1;
}

bool SymbolTable::declareSymbol(const Symbol& sym) {
    if (scopeStack.empty()) {
        return false;
    }

    Scope& current = scopeStack.back();
    // Reject redeclaration inside the same scope
    if (current.symbols.find(sym.name) != current.symbols.end()) {
        return false;
    }

    Symbol copy = sym;
    copy.scopeLevel = current.level;
    copy.scopeName = current.name;

    current.symbols[copy.name] = copy;
    recordedSymbols.push_back(copy);
    return true;
}

Symbol* SymbolTable::lookupSymbol(const std::string& name) {
    // Search from innermost scope outward toward global scope
    for (int i = (int)scopeStack.size() - 1; i >= 0; i--) {
        auto it = scopeStack[i].symbols.find(name);
        if (it != scopeStack[i].symbols.end()) {
            return &(it->second);
        }
    }
    return nullptr;
}

Symbol* SymbolTable::lookupCurrentScope(const std::string& name) {
    if (scopeStack.empty()) {
        return nullptr;
    }
    Scope& current = scopeStack.back();
    auto it = current.symbols.find(name);
    if (it != current.symbols.end()) {
        return &(it->second);
    }
    return nullptr;
}

std::string SymbolTable::makeMangledName(const std::string& name,
                                         const std::vector<DataType>& paramTypes) {
    // Example: add(NUM, NUM) -> "add__NUM_NUM"
    std::string mangled = name + "__";
    if (paramTypes.empty()) {
        mangled += "VOID";
        return mangled;
    }
    for (int i = 0; i < (int)paramTypes.size(); i++) {
        if (i > 0) mangled += "_";
        mangled += dataTypeToString(paramTypes[i]);
    }
    return mangled;
}

bool SymbolTable::declareFunction(const FunctionSymbol& fn) {
    std::vector<FunctionSymbol>& list = functions[fn.name];

    // Two overloads conflict only if they have the exact same parameter types
    for (const FunctionSymbol& existing : list) {
        if (existing.paramTypes == fn.paramTypes) {
            return false;
        }
    }

    list.push_back(fn);
    recordedFunctions.push_back(fn);
    return true;
}

std::vector<FunctionSymbol> SymbolTable::getOverloads(const std::string& name) const {
    auto it = functions.find(name);
    if (it == functions.end()) {
        return {};
    }
    return it->second;
}

void SymbolTable::print(std::ostream& out) const {
    out << "--- Variables & Arrays ---\n";
    out << std::left
        << std::setw(16) << "NAME"
        << std::setw(10) << "TYPE"
        << std::setw(10) << "KIND"
        << std::setw(16) << "SCOPE"
        << "LINE\n";
    out << std::string(60, '-') << "\n";

    for (const Symbol& s : recordedSymbols) {
        std::string kind = s.isArray ? ("ARRAY[" + std::to_string(s.arraySize) + "]") : "VAR";
        out << std::left
            << std::setw(16) << s.name
            << std::setw(10) << dataTypeToString(s.type)
            << std::setw(10) << kind
            << std::setw(16) << (s.scopeName + "(" + std::to_string(s.scopeLevel) + ")")
            << s.line << "\n";
    }

    out << "\n--- Functions ---\n";
    for (const FunctionSymbol& fn : recordedFunctions) {
        out << dataTypeToString(fn.returnType) << " " << fn.name << "(";
        for (int i = 0; i < (int)fn.paramTypes.size(); i++) {
            if (i > 0) out << ", ";
            out << dataTypeToString(fn.paramTypes[i]);
        }
        out << ")  [mangled: " << fn.mangledName << ", line " << fn.line << "]\n";
    }
}

} // namespace phoenix
