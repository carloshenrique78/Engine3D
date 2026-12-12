#pragma once

#include "types.h"
#include <cstdlib>
#include <cctype>

enum TokenKind : u8 {
    TOK_EOF = 0,
    TOK_IDENT,
    TOK_NUMBER,
    TOK_STRING,
    TOK_LBRACE,    // {
    TOK_RBRACE,    // }
    TOK_LBRACKET,  // [
    TOK_RBRACKET,  // ]
    TOK_ERROR
};

struct Token {
    TokenKind kind = TOK_EOF;
    Str text{};
    f64 num_val = 0.0;
    i32 line = 1;
};

struct Lexer {
    const char* src = nullptr;
    size_t len = 0;
    size_t pos = 0;
    i32 line = 1;
    bool has_peek = false;
    Token peeked{};
};

inline Lexer lexer_init(Str source) {
    Lexer l{};
    l.src = source.data;
    l.len = source.len;
    l.pos = 0;
    l.line = 1;
    return l;
}

inline void lexer_skip_whitespace_and_comments(Lexer* l) {
    while (l->pos < l->len) {
        char c = l->src[l->pos];
        if (c == ' ' || c == '\t' || c == '\r' || c == ',') {
            l->pos++;
        } else if (c == '\n') {
            l->pos++;
            l->line++;
        } else if (c == '#') {
            while (l->pos < l->len && l->src[l->pos] != '\n') {
                l->pos++;
            }
        } else {
            break;
        }
    }
}

inline Token lexer_scan_next(Lexer* l) {
    lexer_skip_whitespace_and_comments(l);

    Token tok{};
    tok.line = l->line;

    if (l->pos >= l->len) {
        tok.kind = TOK_EOF;
        return tok;
    }

    char c = l->src[l->pos];

    if (c == '{') { l->pos++; tok.kind = TOK_LBRACE;   tok.text = { l->src + l->pos - 1, 1 }; return tok; }
    if (c == '}') { l->pos++; tok.kind = TOK_RBRACE;   tok.text = { l->src + l->pos - 1, 1 }; return tok; }
    if (c == '[') { l->pos++; tok.kind = TOK_LBRACKET; tok.text = { l->src + l->pos - 1, 1 }; return tok; }
    if (c == ']') { l->pos++; tok.kind = TOK_RBRACKET; tok.text = { l->src + l->pos - 1, 1 }; return tok; }

    // String entre aspas "..."
    if (c == '"') {
        l->pos++; // pula aspa inicial
        size_t start = l->pos;
        while (l->pos < l->len && l->src[l->pos] != '"') {
            if (l->src[l->pos] == '\n') l->line++;
            if (l->src[l->pos] == '\\' && l->pos + 1 < l->len) {
                l->pos += 2;
            } else {
                l->pos++;
            }
        }
        if (l->pos >= l->len) {
            tok.kind = TOK_ERROR;
            tok.text = str_lit("String nao fechada");
            return tok;
        }
        tok.kind = TOK_STRING;
        tok.text = Str{ l->src + start, l->pos - start };
        l->pos++; // pula aspa final
        return tok;
    }

    // Numero (inteiro ou ponto flutuante, com sinal opcional)
    bool is_neg_num = (c == '-' && l->pos + 1 < l->len && std::isdigit(static_cast<unsigned char>(l->src[l->pos + 1])));
    if (std::isdigit(static_cast<unsigned char>(c)) || is_neg_num) {
        size_t start = l->pos;
        if (c == '-') l->pos++;
        while (l->pos < l->len && std::isdigit(static_cast<unsigned char>(l->src[l->pos]))) {
            l->pos++;
        }
        if (l->pos < l->len && l->src[l->pos] == '.') {
            l->pos++;
            while (l->pos < l->len && std::isdigit(static_cast<unsigned char>(l->src[l->pos]))) {
                l->pos++;
            }
        }
        char num_buf[64];
        size_t nlen = l->pos - start;
        if (nlen >= sizeof(num_buf)) nlen = sizeof(num_buf) - 1;
        std::memcpy(num_buf, l->src + start, nlen);
        num_buf[nlen] = '\0';

        tok.kind = TOK_NUMBER;
        tok.text = Str{ l->src + start, l->pos - start };
        tok.num_val = std::strtod(num_buf, nullptr);
        return tok;
    }

    // Identificador (letras, digitos, _, -, ., /)
    if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
        size_t start = l->pos;
        while (l->pos < l->len) {
            char ch = l->src[l->pos];
            if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-' || ch == '.' || ch == '/') {
                l->pos++;
            } else {
                break;
            }
        }
        tok.kind = TOK_IDENT;
        tok.text = Str{ l->src + start, l->pos - start };
        return tok;
    }

    tok.kind = TOK_ERROR;
    tok.text = Str{ l->src + l->pos, 1 };
    l->pos++;
    return tok;
}

inline Token lexer_peek(Lexer* l) {
    if (!l->has_peek) {
        l->peeked = lexer_scan_next(l);
        l->has_peek = true;
    }
    return l->peeked;
}

inline Token lexer_next(Lexer* l) {
    if (l->has_peek) {
        l->has_peek = false;
        return l->peeked;
    }
    return lexer_scan_next(l);
}

inline bool lexer_expect_kind(Lexer* l, TokenKind expected, Token* out = nullptr) {
    Token t = lexer_next(l);
    if (t.kind != expected) return false;
    if (out) *out = t;
    return true;
}

inline bool lexer_read_i32(Lexer* l, i32* out) {
    Token t{};
    if (!lexer_expect_kind(l, TOK_NUMBER, &t)) return false;
    *out = static_cast<i32>(t.num_val);
    return true;
}

inline bool lexer_read_f32(Lexer* l, f32* out) {
    Token t{};
    if (!lexer_expect_kind(l, TOK_NUMBER, &t)) return false;
    *out = static_cast<f32>(t.num_val);
    return true;
}

inline bool lexer_read_str(Lexer* l, Str* out) {
    Token t{};
    if (!lexer_expect_kind(l, TOK_STRING, &t)) return false;
    *out = t.text;
    return true;
}

// Ignora um bloco { ... } inteiro caso uma chave desconhecida apareca no arquivo
inline bool lexer_skip_block(Lexer* l) {
    if (!lexer_expect_kind(l, TOK_LBRACE)) return false;
    i32 depth = 1;
    while (depth > 0) {
        Token t = lexer_next(l);
        if (t.kind == TOK_EOF || t.kind == TOK_ERROR) return false;
        if (t.kind == TOK_LBRACE) depth++;
        else if (t.kind == TOK_RBRACE) depth--;
    }
    return true;
}