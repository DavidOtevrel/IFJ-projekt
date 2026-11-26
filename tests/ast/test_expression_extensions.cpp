/**
 * IFJ26
 * @file test_expression_extrnsions.cpp
 *
 * @brief GoogleTest unit tests of extension expression AST functions and DataType initialization
 *
 * AI-generated (Claude), prompt: "prosim napis GoogleTest unit test pro rozsireni expression ast"
 */
#include <gtest/gtest.h>

#include <cstring>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <vector>

extern "C" {
#include "ast.h"
}

namespace {

// ---------------------------------------------------------------------------
// pomocne nastroje
// ---------------------------------------------------------------------------

// RAII drzak korene stromu - uvolni cely strom i pri selhani ASSERT_*
struct ExprDeleter {
  void operator()(ExprNode* n) const { ast_expr_destroy(n); }
};
using Expr = std::unique_ptr<ExprNode, ExprDeleter>;

// chyba pri priprave dat (alokace) -> vyjimka, GoogleTest ji zachyti jako selhani
void must(ErrorCode e) {
  if (e != ERR_OK) throw std::runtime_error("setup failed, ErrorCode " + std::to_string((int)e));
}

ExprNode* mk_int(long long v, int line = 1) {
  ExprNode* n = nullptr;
  must(ast_expr_create_int(v, line, &n));
  return n;
}

ExprNode* mk_double(double v, int line = 1) {
  ExprNode* n = nullptr;
  must(ast_expr_create_double(v, line, &n));
  return n;
}

ExprNode* mk_str(const char* s, int line = 1) {
  ExprNode* n = nullptr;
  must(ast_expr_create_string(s, line, &n));
  return n;
}

ExprNode* mk_var(const char* name, int line = 1) {
  ExprNode* n = nullptr;
  must(ast_expr_create_variable(name, line, &n));
  return n;
}

ExprNode* mk_bool(bool v, int line = 1) {
  ExprNode* n = nullptr;
  must(ast_expr_create_bool(v, line, &n));
  return n;
}

ExprNode* mk_bin(Operator op, ExprNode* l, ExprNode* r, int line = 1) {
  ExprNode* n = nullptr;
  must(ast_expr_create_binary(op, l, r, line, &n));
  return n;
}

ExprNode* mk_un(Operator op, ExprNode* operand, int line = 1) {
  ExprNode* n = nullptr;
  must(ast_expr_create_unary(op, operand, line, &n));
  return n;
}

ExprNode* mk_if(ExprNode* c, ExprNode* t, ExprNode* e, int line = 1) {
  ExprNode* n = nullptr;
  must(ast_expr_create_if(c, t, e, line, &n));
  return n;
}

// jeden seznam argumentu "( a, b, ... )"
ArgList mk_args(std::initializer_list<ExprNode*> items = {}) {
  ArgList al = {nullptr, 0};
  for (ExprNode* it : items) must(ast_arglist_add(&al, it));
  return al;
}

// pole seznamu argumentu "(...)(...)..."
struct Lists {
  ArgList* lists = nullptr;
  int count = 0;
};

Lists mk_lists(std::initializer_list<ArgList> items) {
  Lists r;
  for (const ArgList& al : items) must(ast_arglists_add(&r.lists, &r.count, al));
  return r;
}

ExprNode* mk_call(const char* name, std::initializer_list<ArgList> lists = {}, int line = 1) {
  Lists l = mk_lists(lists);
  ExprNode* n = nullptr;
  must(ast_expr_create_call(name, l.lists, l.count, line, &n));
  return n;
}

ExprNode* mk_member(ExprNode* receiver, const char* name, std::initializer_list<ArgList> lists = {},
                    int line = 1) {
  Lists l = mk_lists(lists);
  ExprNode* n = nullptr;
  must(ast_expr_create_member(receiver, name, l.lists, l.count, line, &n));
  return n;
}

ExprNode* mk_interp(std::initializer_list<ExprNode*> items, int line = 1) {
  ExprNode** parts = nullptr;
  int count = 0;
  for (ExprNode* it : items) must(ast_parts_add(&parts, &count, it));
  ExprNode* n = nullptr;
  must(ast_expr_create_interp_string(parts, count, line, &n));
  return n;
}

// zkratky pro pristup k potomkum
ArgList& call_list(ExprNode* c, int i) { return c->data.kind_call.arg_lists[i]; }
ArgList& member_list(ExprNode* m, int i) { return m->data.kind_member.arg_lists[i]; }

// ---------------------------------------------------------------------------
// BOOLTHEN - literaly true/false, !, &&, ||
// ---------------------------------------------------------------------------

TEST(AstBool, Literals) {
  Expr t(mk_bool(true, 3));
  Expr f(mk_bool(false, 4));

  EXPECT_EQ(t->kind, KIND_BOOL);
  EXPECT_EQ(t->type, TYPE_BOOLEAN);
  EXPECT_EQ(t->line, 3);
  EXPECT_TRUE(t->data.kind_bool.truth_value);

  EXPECT_EQ(f->kind, KIND_BOOL);
  EXPECT_EQ(f->type, TYPE_BOOLEAN);
  EXPECT_EQ(f->line, 4);
  EXPECT_FALSE(f->data.kind_bool.truth_value);
}

TEST(AstBool, OperatorsStructure) {
  // !a && (b || c)
  ExprNode* a = mk_var("a");
  ExprNode* b = mk_var("b");
  ExprNode* c = mk_var("c");
  ExprNode* not_a = mk_un(OP_NOT, a);
  ExprNode* or_bc = mk_bin(OP_OR, b, c);
  Expr root(mk_bin(OP_AND, not_a, or_bc));

  EXPECT_EQ(root->kind, KIND_BINARY);
  EXPECT_EQ(root->type, TYPE_UNKNOWN);  // typ urci semanticka analyza
  EXPECT_EQ(root->data.kind_binary.op, OP_AND);
  EXPECT_EQ(root->data.kind_binary.left_operand, not_a);
  EXPECT_EQ(root->data.kind_binary.right_operand, or_bc);

  EXPECT_EQ(not_a->kind, KIND_UNARY);
  EXPECT_EQ(not_a->type, TYPE_UNKNOWN);
  EXPECT_EQ(not_a->data.kind_unary.op, OP_NOT);
  EXPECT_EQ(not_a->data.kind_unary.operand, a);

  EXPECT_EQ(or_bc->data.kind_binary.op, OP_OR);
  EXPECT_EQ(or_bc->data.kind_binary.left_operand, b);
  EXPECT_EQ(or_bc->data.kind_binary.right_operand, c);
}

TEST(AstBool, ComparisonOfBools) {
  // true == (x < 3)
  Expr eq(mk_bin(OP_EQ, mk_bool(true), mk_bin(OP_LT, mk_var("x"), mk_int(3))));

  EXPECT_EQ(eq->data.kind_binary.op, OP_EQ);
  EXPECT_EQ(eq->data.kind_binary.left_operand->kind, KIND_BOOL);
  EXPECT_EQ(eq->data.kind_binary.right_operand->data.kind_binary.op, OP_LT);
}

// ---------------------------------------------------------------------------
// FUNEXP + PARAMLISTS - volani funkci ve vyrazech
// ---------------------------------------------------------------------------

TEST(AstCall, WithoutArgList) {
  // PARAMLISTS: "answer" - funkce bez seznamu parametru, volani bez zavorek
  Expr c(mk_call("answer", {}, 7));

  EXPECT_EQ(c->kind, KIND_CALL);
  EXPECT_EQ(c->type, TYPE_UNKNOWN);
  EXPECT_EQ(c->line, 7);
  EXPECT_STREQ(c->data.kind_call.name, "answer");
  EXPECT_EQ(c->data.kind_call.arg_lists, nullptr);
  EXPECT_EQ(c->data.kind_call.arg_list_count, 0);
  EXPECT_EQ(c->data.kind_call.sym, nullptr);
}

TEST(AstCall, WithEmptyArgList) {
  // answerWithParens() - jeden prazdny seznam se lisi od zadneho seznamu
  Expr c(mk_call("answerWithParens", {mk_args()}, 8));

  EXPECT_EQ(c->data.kind_call.arg_list_count, 1);
  ASSERT_NE(c->data.kind_call.arg_lists, nullptr);
  EXPECT_EQ(call_list(c.get(), 0).argument_count, 0);
}

TEST(AstCall, CopiesName) {
  char buf[] = "foo";
  Expr c(mk_call(buf));
  buf[0] = 'X';  // zmena originalu se nesmi projevit

  EXPECT_STREQ(c->data.kind_call.name, "foo");
  EXPECT_NE(c->data.kind_call.name, buf);
}

TEST(AstCall, ArgumentOrder) {
  // subStr("abcd", 1, 3)
  ExprNode* s = mk_str("abcd");
  ExprNode* a = mk_int(1);
  ExprNode* b = mk_int(3);
  Expr c(mk_call("subStr", {mk_args({s, a, b})}));

  ArgList& al = call_list(c.get(), 0);
  ASSERT_EQ(al.argument_count, 3);
  EXPECT_EQ(al.arguments[0], s);
  EXPECT_EQ(al.arguments[1], a);
  EXPECT_EQ(al.arguments[2], b);
  EXPECT_EQ(al.arguments[0]->kind, KIND_STRING);
  EXPECT_EQ(al.arguments[2]->data.kind_int.value, 3);
}

TEST(AstCall, NestedFunexp) {
  // 2 * factorial(readInt() + 1)
  ExprNode* read = mk_call("readInt", {mk_args()});
  ExprNode* plus = mk_bin(OP_ADD, read, mk_int(1));
  ExprNode* fact = mk_call("factorial", {mk_args({plus})});
  Expr root(mk_bin(OP_MUL, mk_int(2), fact));

  EXPECT_EQ(root->kind, KIND_BINARY);
  EXPECT_EQ(root->data.kind_binary.right_operand, fact);
  EXPECT_EQ(fact->kind, KIND_CALL);
  ASSERT_EQ(call_list(fact, 0).argument_count, 1);

  ExprNode* arg = call_list(fact, 0).arguments[0];
  EXPECT_EQ(arg, plus);
  EXPECT_EQ(arg->data.kind_binary.op, OP_ADD);
  ASSERT_EQ(arg->data.kind_binary.left_operand->kind, KIND_CALL);
  EXPECT_STREQ(arg->data.kind_binary.left_operand->data.kind_call.name, "readInt");
}

TEST(AstCall, DeeplyNested) {
  // print(toStr(result + strLength(subStr("abcd", 1, 3))))
  ExprNode* sub = mk_call("subStr", {mk_args({mk_str("abcd"), mk_int(1), mk_int(3)})});
  ExprNode* len = mk_call("strLength", {mk_args({sub})});
  ExprNode* sum = mk_bin(OP_ADD, mk_var("result"), len);
  ExprNode* to_str = mk_call("toStr", {mk_args({sum})});
  Expr print(mk_call("print", {mk_args({to_str})}));

  ExprNode* cur = print.get();
  EXPECT_STREQ(cur->data.kind_call.name, "print");
  cur = call_list(cur, 0).arguments[0];
  ASSERT_EQ(cur->kind, KIND_CALL);
  EXPECT_STREQ(cur->data.kind_call.name, "toStr");
  cur = call_list(cur, 0).arguments[0];
  ASSERT_EQ(cur->kind, KIND_BINARY);
  cur = cur->data.kind_binary.right_operand;
  ASSERT_EQ(cur->kind, KIND_CALL);
  EXPECT_STREQ(cur->data.kind_call.name, "strLength");
  cur = call_list(cur, 0).arguments[0];
  ASSERT_EQ(cur->kind, KIND_CALL);
  EXPECT_STREQ(cur->data.kind_call.name, "subStr");
  EXPECT_EQ(call_list(cur, 0).argument_count, 3);
}

TEST(AstCall, MultipleArgLists) {
  // PARAMLISTS: add(x)(y)(1)
  Expr c(mk_call("add", {mk_args({mk_var("x")}), mk_args({mk_var("y")}), mk_args({mk_int(1)})}, 2));

  ASSERT_EQ(c->data.kind_call.arg_list_count, 3);
  EXPECT_EQ(call_list(c.get(), 0).arguments[0]->kind, KIND_VARIABLE);
  EXPECT_STREQ(call_list(c.get(), 0).arguments[0]->data.kind_variable.name, "x");
  EXPECT_STREQ(call_list(c.get(), 1).arguments[0]->data.kind_variable.name, "y");
  EXPECT_EQ(call_list(c.get(), 2).arguments[0]->kind, KIND_INT);
}

TEST(AstCall, EmptyThenNonEmptyLists) {
  // PARAMLISTS: offset()(sum) - prazdny seznam se nesmi ztratit
  Expr c(mk_call("offset", {mk_args(), mk_args({mk_var("sum")})}, 3));

  ASSERT_EQ(c->data.kind_call.arg_list_count, 2);
  EXPECT_EQ(call_list(c.get(), 0).argument_count, 0);
  EXPECT_EQ(call_list(c.get(), 1).argument_count, 1);
}

TEST(AstCall, AsReceiverOfMember) {
  // factorial(5).toString   (FUNEXP + VALMEM)
  ExprNode* c = mk_call("factorial", {mk_args({mk_int(5)})});
  Expr m(mk_member(c, "toString"));

  EXPECT_EQ(m->kind, KIND_MEMBER);
  EXPECT_EQ(m->data.kind_member.receiver, c);
  EXPECT_EQ(m->data.kind_member.receiver->kind, KIND_CALL);
}

// ---------------------------------------------------------------------------
// CONTROL - if jako vyraz
// ---------------------------------------------------------------------------

TEST(AstIfExpr, Basic) {
  // if x < 0 then 0 - x else x
  ExprNode* cond = mk_bin(OP_LT, mk_var("x"), mk_int(0));
  ExprNode* then_e = mk_bin(OP_SUB, mk_int(0), mk_var("x"));
  ExprNode* else_e = mk_var("x");
  Expr e(mk_if(cond, then_e, else_e, 5));

  EXPECT_EQ(e->kind, KIND_IF);
  EXPECT_EQ(e->type, TYPE_UNKNOWN);
  EXPECT_EQ(e->line, 5);
  EXPECT_EQ(e->data.kind_if.condition, cond);
  EXPECT_EQ(e->data.kind_if.then_expr, then_e);
  EXPECT_EQ(e->data.kind_if.else_expr, else_e);
  EXPECT_EQ(e->data.kind_if.condition->data.kind_binary.op, OP_LT);
}

TEST(AstIfExpr, ElseIfChain) {
  // if a then 1 else if b then 2 else 3   (else vetev je dalsi KIND_IF)
  ExprNode* inner = mk_if(mk_var("b"), mk_int(2), mk_int(3));
  Expr outer(mk_if(mk_var("a"), mk_int(1), inner));

  EXPECT_EQ(outer->data.kind_if.else_expr, inner);
  EXPECT_EQ(inner->kind, KIND_IF);
  EXPECT_EQ(inner->data.kind_if.then_expr->data.kind_int.value, 2);
  EXPECT_EQ(inner->data.kind_if.else_expr->data.kind_int.value, 3);
}

TEST(AstIfExpr, AsOperands) {
  // (if c then 1 else 2) + (if d then 3 else 4)
  ExprNode* l = mk_if(mk_bool(true), mk_int(1), mk_int(2));
  ExprNode* r = mk_if(mk_bool(false), mk_int(3), mk_int(4));
  Expr sum(mk_bin(OP_ADD, l, r));

  EXPECT_EQ(sum->data.kind_binary.left_operand->kind, KIND_IF);
  EXPECT_EQ(sum->data.kind_binary.right_operand->kind, KIND_IF);
}

TEST(AstIfExpr, WithCallsAndBoolOps) {
  // if !(x == 0) && ok() then f(x) else g(x)
  ExprNode* eq = mk_bin(OP_EQ, mk_var("x"), mk_int(0));
  ExprNode* cond = mk_bin(OP_AND, mk_un(OP_NOT, eq), mk_call("ok", {mk_args()}));
  Expr e(
      mk_if(cond, mk_call("f", {mk_args({mk_var("x")})}), mk_call("g", {mk_args({mk_var("x")})})));

  EXPECT_EQ(e->data.kind_if.condition->data.kind_binary.op, OP_AND);
  EXPECT_EQ(e->data.kind_if.then_expr->kind, KIND_CALL);
  EXPECT_EQ(e->data.kind_if.else_expr->kind, KIND_CALL);
}

// ---------------------------------------------------------------------------
// VALMEM - cleny hodnot (toString, toInt, floor, length)
// ---------------------------------------------------------------------------

TEST(AstMember, Defaults) {
  // "abc".length
  ExprNode* recv = mk_str("abc");
  Expr m(mk_member(recv, "length", {}, 9));

  EXPECT_EQ(m->kind, KIND_MEMBER);
  EXPECT_EQ(m->type, TYPE_UNKNOWN);
  EXPECT_EQ(m->line, 9);
  EXPECT_EQ(m->data.kind_member.receiver, recv);
  EXPECT_STREQ(m->data.kind_member.name, "length");
  EXPECT_EQ(m->data.kind_member.variant, MEMBER_UNKNOWN);  // nastavi semantika
  EXPECT_EQ(m->data.kind_member.arg_lists, nullptr);
  EXPECT_EQ(m->data.kind_member.arg_list_count, 0);
  EXPECT_EQ(m->data.kind_member.sym, nullptr);
}

TEST(AstMember, CopiesName) {
  char buf[] = "toString";
  Expr m(mk_member(mk_int(1), buf));
  buf[0] = 'X';

  EXPECT_STREQ(m->data.kind_member.name, "toString");
  EXPECT_NE(m->data.kind_member.name, buf);
}

TEST(AstMember, Chain) {
  // number.floor.toInt  -> member(member(number, floor), toInt)
  ExprNode* number = mk_var("number");
  ExprNode* floor_m = mk_member(number, "floor");
  Expr to_int(mk_member(floor_m, "toInt"));

  EXPECT_EQ(to_int->data.kind_member.receiver, floor_m);
  EXPECT_STREQ(to_int->data.kind_member.name, "toInt");
  EXPECT_EQ(floor_m->data.kind_member.receiver, number);
  EXPECT_STREQ(floor_m->data.kind_member.name, "floor");
  EXPECT_EQ(number->kind, KIND_VARIABLE);
}

TEST(AstMember, OnDoubleLiteral) {
  // (1.2345).toString
  Expr m(mk_member(mk_double(1.2345), "toString"));

  EXPECT_EQ(m->data.kind_member.receiver->kind, KIND_DOUBLE);
  EXPECT_EQ(m->data.kind_member.receiver->type, TYPE_DOUBLE);
}

TEST(AstMember, OnBinaryReceiver) {
  // (a + b).toString
  Expr m(mk_member(mk_bin(OP_ADD, mk_var("a"), mk_var("b")), "toString"));

  EXPECT_EQ(m->data.kind_member.receiver->kind, KIND_BINARY);
}

// ---------------------------------------------------------------------------
// EXTKW - volani rozsirujicich metod (+ PARAMLISTS u metod)
// ---------------------------------------------------------------------------

TEST(AstExtMethod, WithoutParens) {
  // x.twice
  Expr m(mk_member(mk_var("x"), "twice"));

  EXPECT_EQ(m->data.kind_member.arg_list_count, 0);
  EXPECT_EQ(m->data.kind_member.arg_lists, nullptr);
}

TEST(AstExtMethod, WithEmptyParens) {
  // x.foo()   - jeden prazdny seznam != bezparametricka metoda
  Expr m(mk_member(mk_var("x"), "foo", {mk_args()}));

  ASSERT_EQ(m->data.kind_member.arg_list_count, 1);
  EXPECT_EQ(member_list(m.get(), 0).argument_count, 0);
}

TEST(AstExtMethod, WithArgument) {
  // x.plus(12)
  Expr m(mk_member(mk_var("x"), "plus", {mk_args({mk_int(12)})}));

  ASSERT_EQ(m->data.kind_member.arg_list_count, 1);
  ASSERT_EQ(member_list(m.get(), 0).argument_count, 1);
  EXPECT_EQ(member_list(m.get(), 0).arguments[0]->data.kind_int.value, 12);
}

TEST(AstExtMethod, MultipleLists) {
  // EXTKW + PARAMLISTS: x.m()(1)(a + b)
  Expr m(mk_member(
      mk_var("x"), "m",
      {mk_args(), mk_args({mk_int(1)}), mk_args({mk_bin(OP_ADD, mk_var("a"), mk_var("b"))})}));

  ASSERT_EQ(m->data.kind_member.arg_list_count, 3);
  EXPECT_EQ(member_list(m.get(), 0).argument_count, 0);
  EXPECT_EQ(member_list(m.get(), 1).argument_count, 1);
  EXPECT_EQ(member_list(m.get(), 2).arguments[0]->kind, KIND_BINARY);
}

TEST(AstExtMethod, ChainWithArgs) {
  // x.plus(1).plus(2).twice
  ExprNode* p1 = mk_member(mk_var("x"), "plus", {mk_args({mk_int(1)})});
  ExprNode* p2 = mk_member(p1, "plus", {mk_args({mk_int(2)})});
  Expr tw(mk_member(p2, "twice"));

  EXPECT_EQ(tw->data.kind_member.receiver, p2);
  EXPECT_EQ(p2->data.kind_member.receiver, p1);
  EXPECT_EQ(p1->data.kind_member.receiver->kind, KIND_VARIABLE);
  EXPECT_EQ(member_list(p2, 0).arguments[0]->data.kind_int.value, 2);
}

TEST(AstExtMethod, ArgumentIsMemberAndCall) {
  // x.plus(y.twice + f(1))   (FUNEXP + EXTKW + VALMEM dohromady)
  ExprNode* y_twice = mk_member(mk_var("y"), "twice");
  ExprNode* f1 = mk_call("f", {mk_args({mk_int(1)})});
  ExprNode* sum = mk_bin(OP_ADD, y_twice, f1);
  Expr m(mk_member(mk_var("x"), "plus", {mk_args({sum})}));

  ExprNode* arg = member_list(m.get(), 0).arguments[0];
  EXPECT_EQ(arg, sum);
  EXPECT_EQ(arg->data.kind_binary.left_operand->kind, KIND_MEMBER);
  EXPECT_EQ(arg->data.kind_binary.right_operand->kind, KIND_CALL);
}

// ---------------------------------------------------------------------------
// INTERPOLATEDS - s"..."
// ---------------------------------------------------------------------------

TEST(AstInterp, Parts) {
  // s"$name${n + 1} costs $$0"
  ExprNode* p_name = mk_var("name");
  ExprNode* p_expr = mk_bin(OP_ADD, mk_var("n"), mk_int(1));
  ExprNode* p_text = mk_str(" costs $0");  // $$ je uz dekodovano na $
  Expr s(mk_interp({p_name, p_expr, p_text}, 12));

  EXPECT_EQ(s->kind, KIND_INTERP_STRING);
  EXPECT_EQ(s->type, TYPE_STRING);  // vysledek je vzdy String
  EXPECT_EQ(s->line, 12);
  ASSERT_EQ(s->data.kind_interp_string.part_count, 3);
  EXPECT_EQ(s->data.kind_interp_string.parts[0], p_name);
  EXPECT_EQ(s->data.kind_interp_string.parts[1], p_expr);
  EXPECT_EQ(s->data.kind_interp_string.parts[2], p_text);
  EXPECT_EQ(p_name->kind, KIND_VARIABLE);
  EXPECT_EQ(p_text->kind, KIND_STRING);
  EXPECT_STREQ(p_text->data.kind_string.string_start, " costs $0");
}

TEST(AstInterp, Empty) {
  // s""
  Expr s(mk_interp({}));

  EXPECT_EQ(s->kind, KIND_INTERP_STRING);
  EXPECT_EQ(s->type, TYPE_STRING);
  EXPECT_EQ(s->data.kind_interp_string.parts, nullptr);
  EXPECT_EQ(s->data.kind_interp_string.part_count, 0);
}

TEST(AstInterp, WithFunexpAndMember) {
  // s"len=${toStr(strLength(t))} up=${x.twice}"
  ExprNode* len = mk_call("strLength", {mk_args({mk_var("t")})});
  Expr s(mk_interp({mk_str("len="), mk_call("toStr", {mk_args({len})}), mk_str(" up="),
                    mk_member(mk_var("x"), "twice")}));

  ASSERT_EQ(s->data.kind_interp_string.part_count, 4);
  EXPECT_EQ(s->data.kind_interp_string.parts[1]->kind, KIND_CALL);
  EXPECT_EQ(s->data.kind_interp_string.parts[3]->kind, KIND_MEMBER);
}

TEST(AstInterp, NestedInCallAndConcat) {
  // print(s"a$b" + "c")
  ExprNode* s = mk_interp({mk_str("a"), mk_var("b")});
  Expr call(mk_call("print", {mk_args({mk_bin(OP_ADD, s, mk_str("c"))})}));

  ExprNode* arg = call_list(call.get(), 0).arguments[0];
  EXPECT_EQ(arg->data.kind_binary.left_operand, s);
  EXPECT_EQ(s->kind, KIND_INTERP_STRING);
  EXPECT_EQ(s->type, TYPE_STRING);
}

TEST(AstInterp, MultilineTextParts) {
  // s"""He said "hello", $name.\nSecond line."""
  Expr s(mk_interp({mk_str("He said \"hello\", "), mk_var("name"), mk_str(".\nSecond line.", 2)}));

  EXPECT_NE(std::strchr(s->data.kind_interp_string.parts[0]->data.kind_string.string_start, '"'),
            nullptr);
  EXPECT_NE(std::strchr(s->data.kind_interp_string.parts[2]->data.kind_string.string_start, '\n'),
            nullptr);
}

// ---------------------------------------------------------------------------
// pomocne funkce: ast_arglist_add / ast_arglists_add / ast_parts_add
// ---------------------------------------------------------------------------

TEST(AstHelpers, ArglistAddGrowthAndOrder) {
  ArgList al = {nullptr, 0};
  for (int i = 0; i < 100; i++) must(ast_arglist_add(&al, mk_int(i)));

  ASSERT_EQ(al.argument_count, 100);
  for (int i = 0; i < 100; i++) {
    EXPECT_EQ(al.arguments[i]->data.kind_int.value, i) << "index " << i;
  }
  ast_arglist_destroy(&al);
}

TEST(AstHelpers, ArglistDestroyResets) {
  ArgList al = mk_args({mk_int(1), mk_var("a")});
  ast_arglist_destroy(&al);

  EXPECT_EQ(al.arguments, nullptr);
  EXPECT_EQ(al.argument_count, 0);
}

TEST(AstHelpers, ArglistsAddGrowthAndOrder) {
  ArgList* lists = nullptr;
  int count = 0;
  for (int i = 0; i < 20; i++) must(ast_arglists_add(&lists, &count, mk_args({mk_int(i)})));

  ASSERT_EQ(count, 20);
  for (int i = 0; i < 20; i++) {
    ASSERT_EQ(lists[i].argument_count, 1) << "list " << i;
    EXPECT_EQ(lists[i].arguments[0]->data.kind_int.value, i) << "list " << i;
  }
  ast_arglists_destroy(lists, count);
}

TEST(AstHelpers, PartsAddGrowthAndOrder) {
  ExprNode** parts = nullptr;
  int count = 0;
  for (int i = 0; i < 50; i++) must(ast_parts_add(&parts, &count, mk_int(i)));

  ASSERT_EQ(count, 50);
  for (int i = 0; i < 50; i++) {
    EXPECT_EQ(parts[i]->data.kind_int.value, i) << "part " << i;
  }
  ast_parts_destroy(parts, count);
}

TEST(AstHelpers, DestroyNullSafe) {
  ast_expr_destroy(nullptr);
  ast_arglist_destroy(nullptr);
  ast_arglists_destroy(nullptr, 0);
  ast_parts_destroy(nullptr, 0);
  SUCCEED();  // nic nespadlo
}

// ---------------------------------------------------------------------------
// kombinace rozsireni
// ---------------------------------------------------------------------------

TEST(AstCombo, AllExtensionsInOneTree) {
  // if !(x.twice > limit) && flag then s"v=${f(x)(y).toString}" else "no"
  ExprNode* gt = mk_bin(OP_GT, mk_member(mk_var("x"), "twice"), mk_call("limit"));
  ExprNode* cond = mk_bin(OP_AND, mk_un(OP_NOT, gt), mk_var("flag"));

  ExprNode* f = mk_call("f", {mk_args({mk_var("x")}), mk_args({mk_var("y")})});
  ExprNode* interp = mk_interp({mk_str("v="), mk_member(f, "toString")});

  Expr e(mk_if(cond, interp, mk_str("no")));

  EXPECT_EQ(e->kind, KIND_IF);
  ASSERT_EQ(e->data.kind_if.then_expr->kind, KIND_INTERP_STRING);
  EXPECT_EQ(e->data.kind_if.then_expr->data.kind_interp_string.parts[1]->kind, KIND_MEMBER);
  EXPECT_EQ(e->data.kind_if.condition->data.kind_binary.left_operand->kind, KIND_UNARY);
}

}  // namespace