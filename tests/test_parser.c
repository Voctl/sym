#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "parser.h"

static Expr *parse(const char *source) {
  Lexer lexer;
  Parser parser;
  lexer_init(&lexer, source);
  parser_init(&parser, &lexer);
  Expr *expr = parser_parse_expression(&parser);

  assert(expr != NULL);
  assert(parser.current.kind == TOKEN_EOF);
  return expr;
}

static void assert_number(const Expr *expr, const char *value) {
  assert(expr != NULL);
  assert(expr->kind == EXPR_NUMBER);
  assert(strcmp(expr->as.number.lexeme, value) == 0);
}

static void test_precedence(void) {
  Expr *expr = parse("2 + 3 * 4");
  assert(expr->kind == EXPR_BINARY);
  assert(expr->as.binary.op == BINARY_ADD);

  assert_number(expr->as.binary.left, "2");
  Expr *right = expr->as.binary.right;
  assert(right->kind == EXPR_BINARY);
  assert(right->as.binary.op == BINARY_MUL);
  assert_number(right->as.binary.left, "3");
  assert_number(right->as.binary.right, "4");
  expr_free(expr);
}

static void test_parentheses(void){
    Expr *expr = parse("(2 + 3) * 4");

    assert(expr->kind == EXPR_BINARY);
    assert(expr->as.binary.op == BINARY_MUL);
    Expr *left = expr->as.binary.left;
    assert(left->kind == EXPR_BINARY);
    assert(left->as.binary.op == BINARY_ADD);
    assert_number(left->as.binary.left, "2");
    assert_number(left->as.binary.right, "3");
    assert_number(expr->as.binary.right, "4");
    expr_free(expr);
}

static void test_power_associativity(void) {
  Expr *expr = parse("2 ^ 3 ^ 2");
  assert(expr->kind == EXPR_BINARY);
  assert(expr->as.binary.op == BINARY_POW);
  Expr *right = expr->as.binary.right;
  assert(right->kind == EXPR_BINARY);
  assert(right->as.binary.op == BINARY_POW);
  assert_number(expr->as.binary.left, "2");
  assert_number(right->as.binary.left, "3");
  assert_number(right->as.binary.right, "2");
  expr_free(expr);
}

static void test_unary(void) {
  Expr *expr = parse("-2 ^ 2");
  assert(expr->kind == EXPR_UNARY);
  assert(expr->as.unary.op == UNARY_NEGATIVE);
  Expr *operand = expr->as.unary.operand;
  assert(operand->kind == EXPR_BINARY);
  assert(operand->as.binary.op == BINARY_POW);
  expr_free(expr);
}

static void test_negative_power(void) {
  Expr *expr = parse("2 ^ -3");

  assert(expr->kind == EXPR_BINARY);
  assert(expr->as.binary.op == BINARY_POW);
  Expr *right = expr->as.binary.right;

  assert(right->kind == EXPR_UNARY);
  assert(right->as.unary.op == UNARY_NEGATIVE);
  expr_free(expr);
}

static void test_comparison_precedence(void) {
  Expr *expr = parse("1 + 2 < 3 * 4");
  assert(expr->kind == EXPR_BINARY);
  assert(expr->as.binary.op == BINARY_LT);

  Expr *left = expr->as.binary.left;
  assert(left->kind == EXPR_BINARY);
  assert(left->as.binary.op == BINARY_ADD);

  Expr *right = expr->as.binary.right;
  assert(right->kind == EXPR_BINARY);
  assert(right->as.binary.op == BINARY_MUL);
  expr_free(expr);
}

static void test_comparison_operators(void) {
  struct {
    const char *source;
    BinaryOp op;
  } cases[] = {
      {"a == b", BINARY_EQ},
      {"a != b", BINARY_NE},
      {"a < b", BINARY_LT},
      {"a <= b", BINARY_LE},
      {"a > b", BINARY_GT},
      {"a >= b", BINARY_GE},
  };

  for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    Expr *expr = parse(cases[i].source);
    assert(expr->kind == EXPR_BINARY);
    assert(expr->as.binary.op == cases[i].op);
    expr_free(expr);
  }
}

int main(void) {
  test_precedence();
  test_parentheses();
  test_power_associativity();
  test_unary();
  test_negative_power();
  test_comparison_precedence();
  test_comparison_operators();
  puts("parser passed");
  return 0;
}
