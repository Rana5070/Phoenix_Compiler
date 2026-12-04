#ifndef PHOENIX_LEXER_H
#define PHOENIX_LEXER_H

#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace phoenix {

// Every type of token that the Phoenix language supports
enum class TokenType {
    // Program structure keywords
    KW_START,
    KW_STOP,
    KW_PHOENIX,

    // Data type and declaration keywords
    KW_NUM,
    KW_FLOAT,
    KW_CHAR,
    KW_TEXT,
    KW_BOOL,
    KW_VOID,
    KW_ARRAY,
    KW_FUNCTION,
    KW_RETURN,

    // Control flow and loop keywords
    KW_IF,
    KW_ELSE,
    KW_SWITCH,
    KW_CASE,
    KW_DEFAULT,
    KW_BREAK,
    KW_CONTINUE,
    KW_FOR,
    KW_WHILE,
    KW_DO,

    // Input/Output and logical keywords
    KW_INPUT,
    KW_SHOW,
    KW_AND,
    KW_OR,
    KW_NOT,

    // Boolean literal keywords
    KW_TRUE,
    KW_FALSE,

    // User-defined names and constant literals
    IDENTIFIER,
    NUM_LIT,
    FLOAT_LIT,
    CHAR_LIT,
    TEXT_LIT,

    // Arithmetic operators
    PLUS,       // +
    MINUS,      // -
    STAR,       // *
    SLASH,      // /
    PERCENT,    // %

    // Relational operators
    GT,         // >
    LT,         // <
    GTE,        // >=
    LTE,        // <=
    EQ,         // ==
    NEQ,        // !=

    // Assignment operators
    ASSIGN,         // =
    PLUS_ASSIGN,    // +=
    MINUS_ASSIGN,   // -=
    STAR_ASSIGN,    // *=
    SLASH_ASSIGN,   // /=

    // Delimiters / punctuation
    LBRACE,     // {
    RBRACE,     // }
    LPAREN,     // (
    RPAREN,     // )
    LBRACKET,   // [
    RBRACKET,   // ]
    COMMA,      // ,
    COLON,      // :
    SEMICOLON,  // ;

    // Special tokens used by the parser and error handler
    NEWLINE,
    END_OF_FILE,
    INVALID
};

// Stores one recognized token along with where it appeared in the code
struct Token {
    TokenType type;
    std::string lexeme;
    int line;
    int column;
};

// Stores a lexical error message and its exact location
struct LexicalError {
    std::string message;
    int line;
    int column;
};

// Simple chunked input buffer (4 KB at a time) so we don't read 1 byte at a time
class InputBuffer {
public:
    static const int BUFFER_SIZE = 4096;

    explicit InputBuffer(std::istream& input);

    bool isAtEnd();
    char peek();
    char peekNext();
    char advance();

    int getLine() const { return line; }
    int getColumn() const { return column; }

private:
    std::istream& stream;
    std::string buffer;
    int pos;
    bool doneReading;
    int line;
    int column;

    // Refills the buffer when fewer than 'needed' unread characters remain
    void loadMore(int needed);
};

// Lexical analyzer (Scanner): turns raw Phoenix source code into a list of Tokens
class Lexer {
public:
    explicit Lexer(const std::string& sourceCode);

    // Helper to read a .phoenix source file into a string
    static bool loadFile(const std::string& filePath, std::string& outSource, std::string& outError);

    // Main scanning function that produces all tokens and collects any errors
    std::vector<Token> tokenize();

    const std::vector<Token>& getTokens() const { return tokens; }
    const std::vector<LexicalError>& getErrors() const { return errors; }
    bool hasErrors() const { return !errors.empty(); }

    static std::string tokenTypeToString(TokenType type);
    static void printTokens(const std::vector<Token>& tokens, std::ostream& out = std::cout);
    static void printErrors(const std::vector<LexicalError>& errors, std::ostream& out = std::cout);

private:
    std::istringstream sourceStream;
    InputBuffer buffer;
    std::vector<Token> tokens;
    std::vector<LexicalError> errors;
    std::unordered_map<std::string, TokenType> keywords;

    void setupKeywords();
    void skipSpacesAndComments();
    void reportError(const std::string& msg, int line, int col);
    void addNewlineToken(int line, int col);

    // Character classification helpers to keep scanning functions clean
    bool isLetter(char ch) const;
    bool isDigit(char ch) const;
    bool isLetterOrDigit(char ch) const;

    // Separate scanner functions for each token family
    Token readIdentifierOrKeyword();
    Token readNumber();
    Token readString();
    Token readChar();
    Token readOperatorOrDelimiter();
};

} // namespace phoenix

#endif // PHOENIX_LEXER_H
