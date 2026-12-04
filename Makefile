CXX := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -g -Isrc

BUILD_DIR := build

CORE_SRCS := src/lexer/Lexer.cpp \
             src/ast/AST.cpp \
             src/parser/Parser.cpp \
             src/semantic/SymbolTable.cpp \
             src/semantic/SemanticAnalyzer.cpp \
             src/semantic/DAGBuilder.cpp \
             src/intermediate/TACGenerator.cpp \
             src/optimization/Optimizer.cpp \
             src/codegen/CodeGenerator.cpp \
             src/vm/VirtualMachine.cpp

COMPILER_BIN := $(BUILD_DIR)/phoenix_compiler.exe

LEXER_TEST_SRCS := src/lexer/Lexer.cpp tests/test_lexer.cpp
LEXER_TEST_BIN := $(BUILD_DIR)/test_lexer.exe

PARSER_TEST_SRCS := src/lexer/Lexer.cpp src/ast/AST.cpp src/parser/Parser.cpp tests/test_parser.cpp
PARSER_TEST_BIN := $(BUILD_DIR)/test_parser.exe

SEMANTIC_TEST_SRCS := src/lexer/Lexer.cpp src/ast/AST.cpp src/parser/Parser.cpp \
                      src/semantic/SymbolTable.cpp src/semantic/SemanticAnalyzer.cpp \
                      src/semantic/DAGBuilder.cpp tests/test_semantic.cpp
SEMANTIC_TEST_BIN := $(BUILD_DIR)/test_semantic.exe

TAC_TEST_SRCS := src/lexer/Lexer.cpp src/ast/AST.cpp src/parser/Parser.cpp \
                 src/semantic/SymbolTable.cpp src/semantic/SemanticAnalyzer.cpp \
                 src/intermediate/TACGenerator.cpp tests/test_tac.cpp
TAC_TEST_BIN := $(BUILD_DIR)/test_tac.exe

OPT_TEST_SRCS := src/lexer/Lexer.cpp src/ast/AST.cpp src/parser/Parser.cpp \
                 src/semantic/SymbolTable.cpp src/semantic/SemanticAnalyzer.cpp \
                 src/intermediate/TACGenerator.cpp src/optimization/Optimizer.cpp \
                 tests/test_optimizer.cpp
OPT_TEST_BIN := $(BUILD_DIR)/test_optimizer.exe

VM_TEST_SRCS := $(CORE_SRCS) tests/test_codegen_vm.cpp
VM_TEST_BIN := $(BUILD_DIR)/test_codegen_vm.exe

.PHONY: all compiler test_lexer test_parser test_semantic test_tac test_optimizer test_codegen_vm test clean

all: compiler

$(BUILD_DIR):
	if not exist $(BUILD_DIR) mkdir $(BUILD_DIR)

compiler: $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) src/main.cpp -o $(COMPILER_BIN)

test_lexer: $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(LEXER_TEST_SRCS) -o $(LEXER_TEST_BIN)
	./$(LEXER_TEST_BIN)

test_parser: $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(PARSER_TEST_SRCS) -o $(PARSER_TEST_BIN)
	./$(PARSER_TEST_BIN)

test_semantic: $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(SEMANTIC_TEST_SRCS) -o $(SEMANTIC_TEST_BIN)
	./$(SEMANTIC_TEST_BIN)

test_tac: $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(TAC_TEST_SRCS) -o $(TAC_TEST_BIN)
	./$(TAC_TEST_BIN)

test_optimizer: $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(OPT_TEST_SRCS) -o $(OPT_TEST_BIN)
	./$(OPT_TEST_BIN)

test_codegen_vm: $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(VM_TEST_SRCS) -o $(VM_TEST_BIN)
	./$(VM_TEST_BIN)

test: compiler test_lexer test_parser test_semantic test_tac test_optimizer test_codegen_vm

clean:
	if exist $(BUILD_DIR) rmdir /s /q $(BUILD_DIR)
