#include <assert.h>
#include <stdio.h>
#include "tokenizer.h"

static void expect_tokens(const char *source, const TokenKind *expected, size_t count)
{
    Lexer lexer;
    lexer_init(&lexer, source);

    for (size_t i = 0; i < count; i++) {
        Token token = lexer_next_token(&lexer);
        assert(token.kind == expected[i]);
        printf("Token: %-3zu | Kind: %-3d | Text: %.*s\n", i, token.kind, (int)token.length, token.start);
    }
}

int main(void)
{
    const TokenKind expression[] = {
        TOKEN_IDENT,
        TOKEN_CARET,
        TOKEN_NUMBER,
        TOKEN_PLUS,
        TOKEN_NUMBER,
        TOKEN_STAR,
        TOKEN_IDENT,
        TOKEN_EOF
    };

    const TokenKind comparisons[] = {
        TOKEN_IDENT, TOKEN_EQ,
        TOKEN_IDENT, TOKEN_NEQ,
        TOKEN_IDENT, TOKEN_LE,
        TOKEN_IDENT, TOKEN_GE,
        TOKEN_IDENT, TOKEN_LT,
        TOKEN_IDENT, TOKEN_GT,
        TOKEN_IDENT, TOKEN_EOF
    };

    const TokenKind assignment[] = {
        TOKEN_IDENT, TOKEN_ASSIGN,
        TOKEN_IDENT, TOKEN_ARROW,
        TOKEN_IDENT, TOKEN_EOF
    };

    expect_tokens("x^2 + 3*x", expression, sizeof(expression) / sizeof(expression[0]));
    expect_tokens("a == b != c <= d >= e < f > g", comparisons,
                  sizeof(comparisons) / sizeof(comparisons[0]));
    expect_tokens("x = y -> z", assignment, sizeof(assignment) / sizeof(assignment[0]));

    puts("lexer passed");
    return 0;
}
