#include <assert.h>
#include <stdio.h>
#include "tokenizer.h"

int main(void)
{
    const char *source = "x^2 + 3*x";

    TokenKind expected[] = {
        TOKEN_IDENT,
        TOKEN_CARET,
        TOKEN_NUMBER,
        TOKEN_PLUS,
        TOKEN_NUMBER,
        TOKEN_STAR,
        TOKEN_IDENT,
        TOKEN_EOF
    };
    Lexer lexer;
    lexer_init(&lexer, source);

    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        Token token = lexer_next_token(&lexer);
        assert(token.kind == expected[i]);
        printf("Token: %-3zu | Kind: %d | Text: %.*s\n", i, token.kind, (int)token.length, token.start);}

    puts("lexer passed");
    return 0;
}
