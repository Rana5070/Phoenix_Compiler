#include "lexer/Lexer.h"

#include <fstream>
#include <iomanip>

namespace phoenix {

// ============================================================
// InputBuffer Implementation
// ============================================================

InputBuffer::InputBuffer(std::istream& input)
    : stream(input), pos(0), doneReading(false), line(1), column(1) {
    // Load at least 2 characters right away so peek() and peekNext() are ready
    loadMore(2);
}

void InputBuffer::loadMore(int needed) {
    // Keep reading 4 KB chunks until we have enough characters or hit EOF
    while (!doneReading && (int)buffer.size() - pos < needed) {
        // Remove characters we already scanned so the buffer stays small
        if (pos > 0) {
            buffer.erase(0, pos);
            pos = 0;
        }

        char chunk[BUFFER_SIZE];
        stream.read(chunk, BUFFER_SIZE);
        int bytesRead = (int)stream.gcount();

        if (bytesRead > 0) {
            buffer.append(chunk, bytesRead);
        }
        if (stream.eof() || bytesRead == 0) {
            doneReading = true;
        }
    }
}

bool InputBuffer::isAtEnd() {
    loadMore(1);
    return pos >= (int)buffer.size();
}

char InputBuffer::peek() {
    loadMore(1);
    if (pos >= (int)buffer.size()) {
        return '\0';
    }
    return buffer[pos];
}

char InputBuffer::peekNext() {
    // Used when we need 1 character of lookahead (for example: '>=', '==', '//')
    loadMore(2);
    if (pos + 1 >= (int)buffer.size()) {
        return '\0';
    }
    return buffer[pos + 1];
}

char InputBuffer::advance() {
    loadMore(1);
    if (pos >= (int)buffer.size()) {
        return '\0';
    }

    char ch = buffer[pos];
    pos++;

    // Update line and column numbers so errors point to the exact character
    if (ch == '\n') {
        line++;
        column = 1;
    } else {
        column++;
    }
    return ch;
}

// ============================================================
// Lexer Implementation
// ============================================================

Lexer::Lexer(const std::string& sourceCode)
    : sourceStream(sourceCode), buffer(sourceStream) {
    setupKeywords();
}

bool Lexer::loadFile(const std::string& filePath, std::string& outSource, std::string& outError) {
    std::ifstream file(filePath);
    if (!file.is_open()) {
        outError = "Could not open source file: " + filePath;
        return false;
    }
    std::ostringstream text;
    text << file.rdbuf();
    outSource = text.str();
    return true;
}

void Lexer::setupKeywords() {
    // Store all reserved Phoenix keywords so we can separate them from variable names
    keywords["START"]    = TokenType::KW_START;
    keywords["STOP"]     = TokenType::KW_STOP;
    keywords["Phoenix"]     = TokenType::KW_PHOENIX;
    keywords["NUM"]      = TokenType::KW_NUM;
    keywords["FLOAT"]    = TokenType::KW_FLOAT;
    keywords["CHAR"]     = TokenType::KW_CHAR;
    keywords["TEXT"]     = TokenType::KW_TEXT;
    keywords["BOOL"]     = TokenType::KW_BOOL;
    keywords["VOID"]     = TokenType::KW_VOID;
    keywords["ARRAY"]    = TokenType::KW_ARRAY;
    keywords["FUNCTION"] = TokenType::KW_FUNCTION;
    keywords["RETURN"]   = TokenType::KW_RETURN;

    keywords["IF"]       = TokenType::KW_IF;
    keywords["ELSE"]     = TokenType::KW_ELSE;
    keywords["SWITCH"]   = TokenType::KW_SWITCH;
    keywords["CASE"]     = TokenType::KW_CASE;
    keywords["DEFAULT"]  = TokenType::KW_DEFAULT;
    keywords["BREAK"]    = TokenType::KW_BREAK;
    keywords["CONTINUE"] = TokenType::KW_CONTINUE;
    keywords["FOR"]      = TokenType::KW_FOR;
    keywords["WHILE"]    = TokenType::KW_WHILE;
    keywords["DO"]       = TokenType::KW_DO;

    keywords["INPUT"]    = TokenType::KW_INPUT;
    keywords["SHOW"]     = TokenType::KW_SHOW;
    keywords["AND"]      = TokenType::KW_AND;
    keywords["OR"]       = TokenType::KW_OR;
    keywords["NOT"]      = TokenType::KW_NOT;

    keywords["TRUE"]     = TokenType::KW_TRUE;
    keywords["FALSE"]    = TokenType::KW_FALSE;
}

bool Lexer::isLetter(char ch) const {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_';
}

bool Lexer::isDigit(char ch) const {
    return ch >= '0' && ch <= '9';
}

bool Lexer::isLetterOrDigit(char ch) const {
    return isLetter(ch) || isDigit(ch);
}

void Lexer::reportError(const std::string& msg, int line, int col) {
    errors.push_back({msg, line, col});
}

void Lexer::addNewlineToken(int line, int col) {
    // Only add one NEWLINE token if multiple blank or comment lines appear together
    if (tokens.empty() || tokens.back().type == TokenType::NEWLINE) {
        return;
    }
    tokens.push_back({TokenType::NEWLINE, "\\n", line, col});
}

void Lexer::skipSpacesAndComments() {
    while (!buffer.isAtEnd()) {
        char ch = buffer.peek();

        // Skip spaces, tabs, and Windows '\r' (we handle '\n' separately as a NEWLINE token)
        if (ch == ' ' || ch == '\t' || ch == '\r') {
            buffer.advance();
        }
        // Single-line comment: '//' skips everything up to '\n', leaving '\n' intact
        else if (ch == '/' && buffer.peekNext() == '/') {
            while (!buffer.isAtEnd() && buffer.peek() != '\n') {
                buffer.advance();
            }
        } else {
            break;
        }
    }
}

Token Lexer::readIdentifierOrKeyword() {
    int startLine = buffer.getLine();
    int startCol = buffer.getColumn();
    std::string word;

    // Keep reading letters, digits, or underscores
    while (!buffer.isAtEnd() && isLetterOrDigit(buffer.peek())) {
        word += buffer.advance();
    }

    // Check if this word is a reserved keyword; otherwise it is an identifier
    auto found = keywords.find(word);
    if (found != keywords.end()) {
        return {found->second, word, startLine, startCol};
    }
    return {TokenType::IDENTIFIER, word, startLine, startCol};
}

Token Lexer::readNumber() {
    int startLine = buffer.getLine();
    int startCol = buffer.getColumn();
    std::string numText;
    bool isFloat = false;
    bool hasError = false;

    // Read the whole number part first
    while (!buffer.isAtEnd() && isDigit(buffer.peek())) {
        numText += buffer.advance();
    }

    // If we see a decimal point, scan the fractional part of a FLOAT
    if (!buffer.isAtEnd() && buffer.peek() == '.') {
        isFloat = true;
        numText += buffer.advance(); // consume '.'

        // A valid float must have at least one digit after '.'
        if (buffer.isAtEnd() || !isDigit(buffer.peek())) {
            reportError("Invalid floating-point literal '" + numText + "': expected digit after '.'",
                        startLine, startCol);
            hasError = true;
        } else {
            while (!buffer.isAtEnd() && isDigit(buffer.peek())) {
                numText += buffer.advance();
            }
        }

        // Catch invalid numbers with extra dots like 12.34.56
        if (!buffer.isAtEnd() && buffer.peek() == '.') {
            while (!buffer.isAtEnd() && (isDigit(buffer.peek()) || buffer.peek() == '.')) {
                numText += buffer.advance();
            }
            if (!hasError) {
                reportError("Invalid numeric literal '" + numText + "': multiple decimal points",
                            startLine, startCol);
                hasError = true;
            }
        }
    }

    // Catch invalid tokens where letters immediately follow digits, like 123abc
    if (!buffer.isAtEnd() && isLetter(buffer.peek())) {
        while (!buffer.isAtEnd() && isLetterOrDigit(buffer.peek())) {
            numText += buffer.advance();
        }
        reportError("Invalid numeric literal '" + numText + "'", startLine, startCol);
        return {TokenType::INVALID, numText, startLine, startCol};
    }

    if (hasError) {
        return {TokenType::INVALID, numText, startLine, startCol};
    }

    TokenType type = isFloat ? TokenType::FLOAT_LIT : TokenType::NUM_LIT;
    return {type, numText, startLine, startCol};
}

Token Lexer::readString() {
    int startLine = buffer.getLine();
    int startCol = buffer.getColumn();
    buffer.advance(); // skip opening '"'

    std::string text;
    while (!buffer.isAtEnd()) {
        char ch = buffer.peek();

        if (ch == '"') {
            buffer.advance(); // skip closing '"'
            return {TokenType::TEXT_LIT, text, startLine, startCol};
        }
        // Strings cannot span across a newline without closing
        if (ch == '\n') {
            reportError("Unterminated string literal", startLine, startCol);
            return {TokenType::INVALID, text, startLine, startCol};
        }
        // Handle escape sequences such as \n, \t, \r, \", and backslash
        if (ch == '\\') {
            buffer.advance();
            if (buffer.isAtEnd() || buffer.peek() == '\n') {
                reportError("Unterminated string literal", startLine, startCol);
                return {TokenType::INVALID, text, startLine, startCol};
            }
            char esc = buffer.advance();
            if (esc == 'n')       text += '\n';
            else if (esc == 't')  text += '\t';
            else if (esc == 'r')  text += '\r';
            else if (esc == '\\') text += '\\';
            else if (esc == '"')  text += '"';
            else {
                reportError(std::string("Invalid escape sequence '\\") + esc + "' in string",
                            startLine, startCol);
                text += esc;
            }
        } else {
            text += buffer.advance();
        }
    }

    reportError("Unterminated string literal", startLine, startCol);
    return {TokenType::INVALID, text, startLine, startCol};
}

Token Lexer::readChar() {
    int startLine = buffer.getLine();
    int startCol = buffer.getColumn();
    buffer.advance(); // skip opening '\''

    if (buffer.isAtEnd() || buffer.peek() == '\n') {
        reportError("Unterminated character literal", startLine, startCol);
        return {TokenType::INVALID, "", startLine, startCol};
    }
    if (buffer.peek() == '\'') {
        buffer.advance();
        reportError("Empty character literal", startLine, startCol);
        return {TokenType::INVALID, "", startLine, startCol};
    }

    std::string value;
    char ch = buffer.advance();

    if (ch == '\\') {
        if (buffer.isAtEnd() || buffer.peek() == '\n') {
            reportError("Unterminated character literal", startLine, startCol);
            return {TokenType::INVALID, "", startLine, startCol};
        }
        char esc = buffer.advance();
        if (esc == 'n')       value += '\n';
        else if (esc == 't')  value += '\t';
        else if (esc == 'r')  value += '\r';
        else if (esc == '0')  value += '\0';
        else if (esc == '\\') value += '\\';
        else if (esc == '\'') value += '\'';
        else {
            reportError(std::string("Invalid escape sequence '\\") + esc + "' in character literal",
                        startLine, startCol);
            value += esc;
        }
    } else {
        value += ch;
    }

    if (buffer.isAtEnd() || buffer.peek() == '\n') {
        reportError("Unterminated character literal", startLine, startCol);
        return {TokenType::INVALID, value, startLine, startCol};
    }

    // If there is more than one character before closing quote, report error and recover
    if (buffer.peek() != '\'') {
        while (!buffer.isAtEnd() && buffer.peek() != '\'' && buffer.peek() != '\n') {
            value += buffer.advance();
        }
        if (!buffer.isAtEnd() && buffer.peek() == '\'') {
            buffer.advance();
        }
        reportError("Character literal must contain only one character", startLine, startCol);
        return {TokenType::INVALID, value, startLine, startCol};
    }

    buffer.advance(); // skip closing '\''
    return {TokenType::CHAR_LIT, value, startLine, startCol};
}

Token Lexer::readOperatorOrDelimiter() {
    int startLine = buffer.getLine();
    int startCol = buffer.getColumn();
    char ch = buffer.advance();

    // Check 2-character operators first (using peek() after advancing past the first char)
    if (ch == '+') {
        if (buffer.peek() == '=') { buffer.advance(); return {TokenType::PLUS_ASSIGN, "+=", startLine, startCol}; }
        return {TokenType::PLUS, "+", startLine, startCol};
    }
    if (ch == '-') {
        if (buffer.peek() == '=') { buffer.advance(); return {TokenType::MINUS_ASSIGN, "-=", startLine, startCol}; }
        return {TokenType::MINUS, "-", startLine, startCol};
    }
    if (ch == '*') {
        if (buffer.peek() == '=') { buffer.advance(); return {TokenType::STAR_ASSIGN, "*=", startLine, startCol}; }
        return {TokenType::STAR, "*", startLine, startCol};
    }
    if (ch == '/') {
        if (buffer.peek() == '=') { buffer.advance(); return {TokenType::SLASH_ASSIGN, "/=", startLine, startCol}; }
        return {TokenType::SLASH, "/", startLine, startCol};
    }
    if (ch == '%') return {TokenType::PERCENT, "%", startLine, startCol};

    if (ch == '>') {
        if (buffer.peek() == '=') { buffer.advance(); return {TokenType::GTE, ">=", startLine, startCol}; }
        return {TokenType::GT, ">", startLine, startCol};
    }
    if (ch == '<') {
        if (buffer.peek() == '=') { buffer.advance(); return {TokenType::LTE, "<=", startLine, startCol}; }
        return {TokenType::LT, "<", startLine, startCol};
    }
    if (ch == '=') {
        if (buffer.peek() == '=') { buffer.advance(); return {TokenType::EQ, "==", startLine, startCol}; }
        return {TokenType::ASSIGN, "=", startLine, startCol};
    }
    if (ch == '!') {
        if (buffer.peek() == '=') { buffer.advance(); return {TokenType::NEQ, "!=", startLine, startCol}; }
        reportError("Unexpected '!': use 'NOT' for logical negation or '!=' for not-equal",
                    startLine, startCol);
        return {TokenType::INVALID, "!", startLine, startCol};
    }

    // Single-character delimiters
    if (ch == '{') return {TokenType::LBRACE, "{", startLine, startCol};
    if (ch == '}') return {TokenType::RBRACE, "}", startLine, startCol};
    if (ch == '(') return {TokenType::LPAREN, "(", startLine, startCol};
    if (ch == ')') return {TokenType::RPAREN, ")", startLine, startCol};
    if (ch == '[') return {TokenType::LBRACKET, "[", startLine, startCol};
    if (ch == ']') return {TokenType::RBRACKET, "]", startLine, startCol};
    if (ch == ',') return {TokenType::COMMA, ",", startLine, startCol};
    if (ch == ':') return {TokenType::COLON, ":", startLine, startCol};
    if (ch == ';') return {TokenType::SEMICOLON, ";", startLine, startCol};

    // Any other character is not valid in Phoenix
    std::string bad(1, ch);
    reportError("Invalid character '" + bad + "'", startLine, startCol);
    return {TokenType::INVALID, bad, startLine, startCol};
}

std::vector<Token> Lexer::tokenize() {
    tokens.clear();
    errors.clear();

    while (!buffer.isAtEnd()) {
        skipSpacesAndComments();
        if (buffer.isAtEnd()) {
            break;
        }

        char ch = buffer.peek();
        if (ch == '\n') {
            int line = buffer.getLine();
            int col = buffer.getColumn();
            buffer.advance();
            addNewlineToken(line, col);
        } else if (isLetter(ch)) {
            tokens.push_back(readIdentifierOrKeyword());
        } else if (isDigit(ch)) {
            tokens.push_back(readNumber());
        } else if (ch == '"') {
            tokens.push_back(readString());
        } else if (ch == '\'') {
            tokens.push_back(readChar());
        } else {
            tokens.push_back(readOperatorOrDelimiter());
        }
    }

    // Always append END_OF_FILE so the parser knows where input ends
    tokens.push_back({TokenType::END_OF_FILE, "EOF", buffer.getLine(), buffer.getColumn()});
    return tokens;
}

std::string Lexer::tokenTypeToString(TokenType type) {
    switch (type) {
        case TokenType::KW_START:     return "KW_START";
        case TokenType::KW_STOP:      return "KW_STOP";
        case TokenType::KW_PHOENIX:      return "KW_PHOENIX";
        case TokenType::KW_NUM:       return "KW_NUM";
        case TokenType::KW_FLOAT:     return "KW_FLOAT";
        case TokenType::KW_CHAR:      return "KW_CHAR";
        case TokenType::KW_TEXT:      return "KW_TEXT";
        case TokenType::KW_BOOL:      return "KW_BOOL";
        case TokenType::KW_VOID:      return "KW_VOID";
        case TokenType::KW_ARRAY:     return "KW_ARRAY";
        case TokenType::KW_FUNCTION:  return "KW_FUNCTION";
        case TokenType::KW_RETURN:    return "KW_RETURN";
        case TokenType::KW_IF:        return "KW_IF";
        case TokenType::KW_ELSE:      return "KW_ELSE";
        case TokenType::KW_SWITCH:    return "KW_SWITCH";
        case TokenType::KW_CASE:      return "KW_CASE";
        case TokenType::KW_DEFAULT:   return "KW_DEFAULT";
        case TokenType::KW_BREAK:     return "KW_BREAK";
        case TokenType::KW_CONTINUE:  return "KW_CONTINUE";
        case TokenType::KW_FOR:       return "KW_FOR";
        case TokenType::KW_WHILE:     return "KW_WHILE";
        case TokenType::KW_DO:        return "KW_DO";
        case TokenType::KW_INPUT:     return "KW_INPUT";
        case TokenType::KW_SHOW:      return "KW_SHOW";
        case TokenType::KW_AND:       return "KW_AND";
        case TokenType::KW_OR:        return "KW_OR";
        case TokenType::KW_NOT:       return "KW_NOT";
        case TokenType::KW_TRUE:      return "KW_TRUE";
        case TokenType::KW_FALSE:     return "KW_FALSE";
        case TokenType::IDENTIFIER:   return "IDENTIFIER";
        case TokenType::NUM_LIT:      return "NUM_LIT";
        case TokenType::FLOAT_LIT:    return "FLOAT_LIT";
        case TokenType::CHAR_LIT:     return "CHAR_LIT";
        case TokenType::TEXT_LIT:     return "TEXT_LIT";
        case TokenType::PLUS:         return "PLUS";
        case TokenType::MINUS:        return "MINUS";
        case TokenType::STAR:         return "STAR";
        case TokenType::SLASH:        return "SLASH";
        case TokenType::PERCENT:      return "PERCENT";
        case TokenType::GT:           return "GT";
        case TokenType::LT:           return "LT";
        case TokenType::GTE:          return "GTE";
        case TokenType::LTE:          return "LTE";
        case TokenType::EQ:           return "EQ";
        case TokenType::NEQ:          return "NEQ";
        case TokenType::ASSIGN:       return "ASSIGN";
        case TokenType::PLUS_ASSIGN:  return "PLUS_ASSIGN";
        case TokenType::MINUS_ASSIGN: return "MINUS_ASSIGN";
        case TokenType::STAR_ASSIGN:  return "STAR_ASSIGN";
        case TokenType::SLASH_ASSIGN: return "SLASH_ASSIGN";
        case TokenType::LBRACE:       return "LBRACE";
        case TokenType::RBRACE:       return "RBRACE";
        case TokenType::LPAREN:       return "LPAREN";
        case TokenType::RPAREN:       return "RPAREN";
        case TokenType::LBRACKET:     return "LBRACKET";
        case TokenType::RBRACKET:     return "RBRACKET";
        case TokenType::COMMA:        return "COMMA";
        case TokenType::COLON:        return "COLON";
        case TokenType::SEMICOLON:    return "SEMICOLON";
        case TokenType::NEWLINE:      return "NEWLINE";
        case TokenType::END_OF_FILE:  return "END_OF_FILE";
        case TokenType::INVALID:      return "INVALID";
    }
    return "UNKNOWN";
}

void Lexer::printTokens(const std::vector<Token>& tokens, std::ostream& out) {
    out << std::left
        << std::setw(16) << "TOKEN TYPE"
        << std::setw(24) << "LEXEME"
        << std::setw(8) << "LINE"
        << "COLUMN\n";
    out << std::string(56, '-') << "\n";

    for (const Token& tok : tokens) {
        std::string shown = tok.lexeme;
        if (tok.type == TokenType::CHAR_LIT && tok.lexeme == "\n") {
            shown = "\\n";
        } else if (tok.type == TokenType::CHAR_LIT && tok.lexeme == "\t") {
            shown = "\\t";
        }
        out << std::left
            << std::setw(16) << tokenTypeToString(tok.type)
            << std::setw(24) << shown
            << std::setw(8) << tok.line
            << tok.column << "\n";
    }
}

void Lexer::printErrors(const std::vector<LexicalError>& errors, std::ostream& out) {
    for (const LexicalError& err : errors) {
        out << "Lexical Error:\n"
            << err.message << "\n\n"
            << "Line: " << err.line << "\n"
            << "Column: " << err.column << "\n\n";
    }
}

} // namespace phoenix
