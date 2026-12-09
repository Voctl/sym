/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "parser.h"

static void advance(Parser *parser){
    parser->current = lexer_next_token(parser->lexer);
}

static int check(Parser *parser, TokenKind kind){
    return parser->current.kind == kind;
}

static int match(Parser *parser, TokenKind kind){
    if (!check(parser, kind))
        return 0;
    advance(parser);
    return 1;
}

void parser_init(Parser *parser, Lexer *lexer){
    parser->lexer = lexer;
    advance(parser);
}

static Expr *parse_primary(Parser *parser);
static Stmt *parse_block(Parser *parser);
static Expr *parse_power(Parser *parser);
static Expr *parse_unary(Parser *parser);
static Expr *parse_factor(Parser *parser);
static Expr *parse_additive(Parser *parser);
static Expr *parse_comparison(Parser *parser);
static Expr *parse_and(Parser *parser);
static Expr *parse_or(Parser *parser);

static Expr *parse_call(Parser *parser, Token name){
    Expr **arguments = NULL;
    size_t count = 0;
    if (!check(parser, TOKEN_RPAREN)){
        while (1){
            Expr *arg = parser_parse_expression(parser);
            if (!arg)
                goto fail;
            if (count >= SIZE_MAX / sizeof(*arguments)){
                expr_free(arg);
                goto fail;
            }
            Expr **items = realloc(arguments, (count + 1) * sizeof(*arguments));
            if (!items){
                expr_free(arg);
                goto fail;
            }
            arguments = items;
            arguments[count++] = arg;
            if (!match(parser, TOKEN_COMMA))
                break;
        }
    }
    if (!match(parser, TOKEN_RPAREN))
        goto fail;
    Expr *expr = expr_call(name.start, name.length, arguments, count);
    if (!expr)
        goto fail;
    return expr;
fail:
    for (size_t i = 0; i < count; i++)
        expr_free(arguments[i]);
    free(arguments);
    return NULL;
}

static Expr *parse_primary(Parser *parser){
    Token token = parser->current;
    if (match(parser, TOKEN_NUMBER))
        return expr_number(token.start, token.length);
    if (match(parser, TOKEN_TRUE))
        return expr_number("1", 1);
    if (match(parser, TOKEN_FALSE))
        return expr_number("0", 1);
    if (match(parser, TOKEN_IDENT)){
        if (match(parser, TOKEN_LPAREN))
            return parse_call(parser, token);
        return expr_symbol(token.start, token.length);
    }
    if (match(parser, TOKEN_LPAREN)){
        Expr *expr = parser_parse_expression(parser);
        if (!expr || !match(parser, TOKEN_RPAREN)){
            expr_free(expr);
            return NULL;
        }
        return expr;
    }
    return NULL;
}

static Expr *parse_power(Parser *parser){
    Expr *left = parse_primary(parser);
    if (!left)
        return NULL;
    if (!match(parser, TOKEN_CARET))
        return left;
    Expr *right = parse_unary(parser);
    if (!right){
        expr_free(left);
        return NULL;
    }
    Expr *expr = expr_binary(BINARY_POW, left, right);
    if (!expr){
        expr_free(left);
        expr_free(right);
    }
    return expr;
}

static Expr *parse_unary(Parser *parser){
    UnaryOp op;
    if (match(parser, TOKEN_NOT))
        op = UNARY_NOT;
    else if (match(parser, TOKEN_PLUS))
        op = UNARY_POSITIVE;
    else if (match(parser, TOKEN_MINUS))
        op = UNARY_NEGATIVE;
    else
        return parse_power(parser);
    Expr *operand = parse_unary(parser);
    if (!operand)
        return NULL;
    Expr *expr = expr_unary(op, operand);
    if (!expr)
        expr_free(operand);
    return expr;
}

static Expr *parse_factor(Parser *parser){
    Expr *left = parse_unary(parser);
    if (!left)
        return NULL;
    while (check(parser, TOKEN_STAR) || check(parser, TOKEN_SLASH)){
        TokenKind op = parser->current.kind;
        advance(parser);
        Expr *right = parse_unary(parser);
        if (!right){
            expr_free(left);
            return NULL;
        }
        BinaryOp binary_op = (op == TOKEN_STAR) ? BINARY_MUL : BINARY_DIV;
        Expr *expr = expr_binary(binary_op, left, right);
        if (!expr){
            expr_free(left);
            expr_free(right);
            return NULL;
        }
        left = expr;
    }
    return left;
}

/* Addition and subtraction */
static Expr *parse_additive(Parser *parser){
    Expr *left = parse_factor(parser);
    if (!left)
        return NULL;
    while (check(parser, TOKEN_PLUS) || check(parser, TOKEN_MINUS)){
        TokenKind op = parser->current.kind;
        advance(parser);
        Expr *right = parse_factor(parser);
        if (!right){
            expr_free(left);
            return NULL;
        }
        BinaryOp binary_op = (op == TOKEN_PLUS) ? BINARY_ADD : BINARY_SUB;
        Expr *expr = expr_binary(binary_op, left, right);
        if (!expr){
            expr_free(left);
            expr_free(right);
            return NULL;
        }
        left = expr;
    }
    return left;
}

/* Comparison operators: == != < <= > >= */
static Expr *parse_comparison(Parser *parser){
    Expr *left = parse_additive(parser);
    if (!left)
        return NULL;
    while (check(parser, TOKEN_EQ) || check(parser, TOKEN_NEQ) ||
           check(parser, TOKEN_LT) || check(parser, TOKEN_LE) ||
           check(parser, TOKEN_GT) || check(parser, TOKEN_GE)){
        TokenKind op = parser->current.kind;
        advance(parser);
        Expr *right = parse_additive(parser);
        if (!right){
            expr_free(left);
            return NULL;
        }
        BinaryOp binary_op;
        switch (op){
        case TOKEN_EQ:  binary_op = BINARY_EQ; break;
        case TOKEN_NEQ: binary_op = BINARY_NE; break;
        case TOKEN_LT:  binary_op = BINARY_LT; break;
        case TOKEN_LE:  binary_op = BINARY_LE; break;
        case TOKEN_GT:  binary_op = BINARY_GT; break;
        default:        binary_op = BINARY_GE; break;
        }
        Expr *expr = expr_binary(binary_op, left, right);
        if (!expr){
            expr_free(left);
            expr_free(right);
            return NULL;
        }
        left = expr;
    }
    return left;
}

/* Logical AND: binds tighter than OR, looser than comparisons */
static Expr *parse_and(Parser *parser){
    Expr *left = parse_comparison(parser);
    if (!left)
        return NULL;
    while (match(parser, TOKEN_AND)){
        Expr *right = parse_comparison(parser);
        if (!right){
            expr_free(left);
            return NULL;
        }
        Expr *expr = expr_binary(BINARY_AND, left, right);
        if (!expr){
            expr_free(left);
            expr_free(right);
            return NULL;
        }
        left = expr;
    }
    return left;
}

/* Logical OR: lowest precedence */
static Expr *parse_or(Parser *parser){
    Expr *left = parse_and(parser);
    if (!left)
        return NULL;
    while (match(parser, TOKEN_OR)){
        Expr *right = parse_and(parser);
        if (!right){
            expr_free(left);
            return NULL;
        }
        Expr *expr = expr_binary(BINARY_OR, left, right);
        if (!expr){
            expr_free(left);
            expr_free(right);
            return NULL;
        }
        left = expr;
    }
    return left;
}

Expr *parser_parse_expression(Parser *parser){
    return parse_or(parser);
}

static void free_parameters(char **parameters, size_t count){
    for (size_t i = 0; i < count; i++)
        free(parameters[i]);
    free(parameters);
}

static Stmt *parse_function(Parser *parser){
    Token name = parser->current;
    if (!match(parser, TOKEN_IDENT) || !match(parser, TOKEN_LPAREN))
        return NULL;
    char **parameters = NULL;
    size_t count = 0;
    if (!check(parser, TOKEN_RPAREN)){
        while (1){
            if (!check(parser, TOKEN_IDENT))
                goto fail;
            Token token = parser->current;
            char *parameter = malloc(token.length + 1);
            if (!parameter)
                goto fail;
            memcpy(parameter, token.start, token.length);
            parameter[token.length] = '\0';
            for (size_t i = 0; i < count; i++){
                if (strcmp(parameters[i], parameter) == 0){
                    free(parameter);
                    goto fail;
                }
            }
            if (count >= SIZE_MAX / sizeof(*parameters)){
                free(parameter);
                goto fail;
            }
            char **items = realloc(parameters, (count + 1) * sizeof(*parameters));
            if (!items){
                free(parameter);
                goto fail;
            }
            parameters = items;
            parameters[count++] = parameter;
            advance(parser);
            if (!match(parser, TOKEN_COMMA))
                break;
        }
    }
    if (!match(parser, TOKEN_RPAREN))
        goto fail;
    Stmt *body = NULL;
    if (match(parser, TOKEN_ASSIGN)){
        Expr *expression = parser_parse_expression(parser);
        if (!expression)
            goto fail;
        body = stmt_expression(expression);
        if (!body){
            expr_free(expression);
            goto fail;
        }
    } else if (check(parser, TOKEN_LBRACE)){
        body = parse_block(parser);
        if (!body)
            goto fail;
    } else {
        goto fail;
    }
    Stmt *stmt = stmt_function(name.start, name.length, parameters, count, body);
    if (!stmt){
        stmt_free(body);
        goto fail;
    }
    match(parser, TOKEN_SEMICOLON);
    return stmt;
fail:
    free_parameters(parameters, count);
    return NULL;
}

/* Block statement: { statement* } */
static Stmt *parse_block(Parser *parser){
    if (!match(parser, TOKEN_LBRACE))
        return NULL;
    Stmt **statements = NULL;
    size_t count = 0;
    while (!check(parser, TOKEN_RBRACE) && !check(parser, TOKEN_EOF)){
        Stmt *stmt = parser_parse_statement(parser);
        if (!stmt)
            goto fail;
        if (count >= SIZE_MAX / sizeof(*statements)){
            stmt_free(stmt);
            goto fail;
        }
        Stmt **items = realloc(statements, (count + 1) * sizeof(*statements));
        if (!items){
            stmt_free(stmt);
            goto fail;
        }
        statements = items;
        statements[count++] = stmt;
    }
    if (!match(parser, TOKEN_RBRACE))
        goto fail;
    Stmt *stmt = stmt_block(statements, count);
    if (!stmt)
        goto fail;
    match(parser, TOKEN_SEMICOLON);
    return stmt;
fail:
    for (size_t i = 0; i < count; i++)
        stmt_free(statements[i]);
    free(statements);
    return NULL;
}

/* If statement: if (expression) block [else (block | if)]; TOKEN_IF already consumed */
static Stmt *parse_if(Parser *parser){
    if (!match(parser, TOKEN_LPAREN))
        return NULL;
    Expr *condition = parser_parse_expression(parser);
    if (!condition)
        return NULL;
    if (!match(parser, TOKEN_RPAREN) || !check(parser, TOKEN_LBRACE)){
        expr_free(condition);
        return NULL;
    }
    Stmt *then_branch = parse_block(parser);
    if (!then_branch){
        expr_free(condition);
        return NULL;
    }
    Stmt *else_branch = NULL;
    if (match(parser, TOKEN_ELSE)){
        if (match(parser, TOKEN_IF))
            else_branch = parse_if(parser);
        else if (check(parser, TOKEN_LBRACE))
            else_branch = parse_block(parser);
        if (!else_branch){
            expr_free(condition);
            stmt_free(then_branch);
            return NULL;
        }
    }
    Stmt *stmt = stmt_if(condition, then_branch, else_branch);
    if (!stmt){
        expr_free(condition);
        stmt_free(then_branch);
        stmt_free(else_branch);
        return NULL;
    }
    match(parser, TOKEN_SEMICOLON);
    return stmt;
}

/* While statement: while (expression) block; TOKEN_WHILE already consumed */
static Stmt *parse_while(Parser *parser){
    if (!match(parser, TOKEN_LPAREN))
        return NULL;
    Expr *condition = parser_parse_expression(parser);
    if (!condition)
        return NULL;
    if (!match(parser, TOKEN_RPAREN) || !check(parser, TOKEN_LBRACE)){
        expr_free(condition);
        return NULL;
    }
    Stmt *body = parse_block(parser);
    if (!body){
        expr_free(condition);
        return NULL;
    }
    Stmt *stmt = stmt_while(condition, body);
    if (!stmt){
        expr_free(condition);
        stmt_free(body);
        return NULL;
    }
    match(parser, TOKEN_SEMICOLON);
    return stmt;
}

/* Return statement: return [expression]; TOKEN_RETURN already consumed */
static Stmt *parse_return(Parser *parser){
    Expr *value = NULL;
    if (!check(parser, TOKEN_RBRACE) && !check(parser, TOKEN_SEMICOLON) && !check(parser, TOKEN_EOF)){
        value = parser_parse_expression(parser);
        if (!value)
            return NULL;
    }
    Stmt *stmt = stmt_return(value);
    if (!stmt){
        expr_free(value);
        return NULL;
    }
    match(parser, TOKEN_SEMICOLON);
    return stmt;
}

Stmt *parser_parse_statement(Parser *parser){
    if (check(parser, TOKEN_LBRACE))
        return parse_block(parser);
    if (match(parser, TOKEN_RETURN))
        return parse_return(parser);
    if (match(parser, TOKEN_WHILE))
        return parse_while(parser);
    if (match(parser, TOKEN_IF))
        return parse_if(parser);
    if (match(parser, TOKEN_FN))
        return parse_function(parser);
    if (match(parser, TOKEN_LET)){
        Token name = parser->current;
        if (!match(parser, TOKEN_IDENT) || !match(parser, TOKEN_ASSIGN))
            return NULL;
        Expr *initializer = parser_parse_expression(parser);
        if (!initializer)
            return NULL;
        Stmt *stmt = stmt_let(name.start, name.length, initializer);
        if (!stmt)
            expr_free(initializer);
        match(parser, TOKEN_SEMICOLON);
        return stmt;
    }
    Expr *expr = parser_parse_expression(parser);
    if (!expr)
        return NULL;
    /* Assignment statement: a bare symbol followed by =. */
    if (expr->kind == EXPR_SYMBOL && check(parser, TOKEN_ASSIGN)){
        advance(parser);
        Expr *value = parser_parse_expression(parser);
        if (!value){
            expr_free(expr);
            return NULL;
        }
        Stmt *assign = stmt_assign(expr->as.symbol.name, strlen(expr->as.symbol.name), value);
        expr_free(expr);
        if (!assign){
            expr_free(value);
            return NULL;
        }
        match(parser, TOKEN_SEMICOLON);
        return assign;
    }
    Stmt *stmt = stmt_expression(expr);
    if (!stmt)
        expr_free(expr);
    match(parser, TOKEN_SEMICOLON);
    return stmt;
}