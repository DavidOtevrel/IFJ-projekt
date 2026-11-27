/**
 * IFJ26
 * @file expression_semantic_extensions_test.cpp
 *
 * @brief GoogleTest unit tests of expression_semantic() for the extensions
 *        BOOLTHEN, FUNEXP, PARAMLISTS, CONTROL (if expression), VALMEM, EXTKW
 *        and INTERPOLATEDS
 *
 * AI-generated (Claude), prompt: "prosimte udelej to timto zpusobem"
 * (in the style of expression_semantic_test.cpp, which was pasted as the example,
 * with ast.h as the source of the node constructors)
 *
 * Notes:
 *  - the real sem_resolve_func is linked, so all functions and extension methods
 *    defined here have an EXPLICIT return type (the resolver is never invoked)
 *  - DefineFunc()/DefineExt() must be called BEFORE DefineVar() in a test
 *    (functions are global, so the body scope is left and entered again)
 */
#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include "ast.h"
#include "error.h"
#include "expression_semantic.h"
#include "symtable.h"
#include "types.h"
}

namespace {

const Operator kLogicalOps[] = {OP_AND, OP_OR};
const Operator kRelationalOps[] = {OP_LT, OP_LE, OP_GT, OP_GE};
const Operator kEqualityOps[] = {OP_EQ, OP_NE};
const Operator kArithmeticOps[] = {OP_ADD, OP_SUB, OP_MUL, OP_DIV};

using Args = std::vector<std::vector<ExprNode*>>;
using Params = std::vector<std::vector<std::pair<std::string, DataType>>>;

class ExpressionSemanticExtTest : public ::testing::Test {
 protected:
  void SetUp() override {
    ASSERT_EQ(symtable_create(&table_), ERR_OK);

    // variables live in a function body scope, so the test pretends to analyze one
    ASSERT_EQ(symtable_insert_func(table_, "test_function", TYPE_UNIT, false, &test_func_), ERR_OK);
    ASSERT_EQ(symtable_enter_func(table_, test_func_), ERR_OK);
  }

  void TearDown() override {
    for (ExprNode* root : roots_) {
      ast_expr_destroy(root);
    }
    symtable_leave_func(table_);  // symmetrical to symtable_enter_func()
    symtable_destroy(table_);
  }

  // ---- node builders ----

  ExprNode* Int(long long value) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_int(value, 1, &node), ERR_OK);
    return node;
  }

  ExprNode* Dbl(double value) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_double(value, 1, &node), ERR_OK);
    return node;
  }

  ExprNode* Str(const char* value) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_string(value, 1, &node), ERR_OK);
    return node;
  }

  ExprNode* Unit() {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_unit(1, &node), ERR_OK);
    return node;
  }

  ExprNode* Bool(bool value = true) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_bool(value, 1, &node), ERR_OK);
    return node;
  }

  ExprNode* Var(const char* name) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_variable(name, 1, &node), ERR_OK);
    return node;
  }

  ExprNode* Neg(ExprNode* operand) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_unary(OP_NEG, operand, 1, &node), ERR_OK);
    return node;
  }

  ExprNode* Not(ExprNode* operand) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_unary(OP_NOT, operand, 1, &node), ERR_OK);
    return node;
  }

  ExprNode* Bin(Operator op, ExprNode* left, ExprNode* right) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_binary(op, left, right, 1, &node), ERR_OK);
    return node;
  }

  /** Args{} = no list (foo), Args(1) = one empty list (foo()) */
  ArgList* BuildArgLists(const Args& lists) {
    ArgList* result = nullptr;
    int count = 0;
    for (const auto& list : lists) {
      ArgList argument_list;
      memset(&argument_list, 0, sizeof(argument_list));
      for (ExprNode* argument : list) {
        EXPECT_EQ(ast_arglist_add(&argument_list, argument), ERR_OK);
      }
      EXPECT_EQ(ast_arglists_add(&result, &count, argument_list), ERR_OK);
    }
    return result;
  }

  ExprNode* Call(const char* name, const Args& lists) {
    ExprNode* node = nullptr;
    EXPECT_EQ(
        ast_expr_create_call(name, BuildArgLists(lists), static_cast<int>(lists.size()), 1, &node),
        ERR_OK);
    return node;
  }

  ExprNode* Member(ExprNode* receiver, const char* name, const Args& lists = Args()) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_member(receiver, name, BuildArgLists(lists),
                                     static_cast<int>(lists.size()), 1, &node),
              ERR_OK);
    return node;
  }

  ExprNode* If(ExprNode* condition, ExprNode* then_expr, ExprNode* else_expr) {
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_if(condition, then_expr, else_expr, 1, &node), ERR_OK);
    return node;
  }

  ExprNode* Interp(const std::vector<ExprNode*>& part_list) {
    ExprNode** parts = nullptr;
    int part_count = 0;
    for (ExprNode* part : part_list) {
      EXPECT_EQ(ast_parts_add(&parts, &part_count, part), ERR_OK);
    }
    ExprNode* node = nullptr;
    EXPECT_EQ(ast_expr_create_interp_string(parts, part_count, 1, &node), ERR_OK);
    return node;
  }

  // ---- symbols ----

  void DefineVar(const char* name, DataType type) {
    Symbol* sym = nullptr;
    ASSERT_EQ(symtable_insert_var(table_, name, type, true, &sym), ERR_OK);
  }

  /** Params() = no list (def f: T), Params(1) = one empty list (def f(): T) */
  void SetParams(Symbol* func, const Params& lists) {
    ParamLists param_lists;
    memset(&param_lists, 0, sizeof(param_lists));
    param_lists.list_count = lists.size();
    if (!lists.empty()) {
      param_lists.lists = static_cast<ParamList*>(calloc(lists.size(), sizeof(ParamList)));
    }
    for (size_t i = 0; i < lists.size(); i++) {
      param_lists.lists[i].param_count = lists[i].size();
      if (!lists[i].empty()) {
        param_lists.lists[i].params = static_cast<Param*>(calloc(lists[i].size(), sizeof(Param)));
      }
      for (size_t j = 0; j < lists[i].size(); j++) {
        param_lists.lists[i].params[j].name = strdup(lists[i][j].first.c_str());
        param_lists.lists[i].params[j].type = lists[i][j].second;
      }
    }
    ASSERT_EQ(symtable_func_take_params(func, &param_lists), ERR_OK);  // ownership moves
  }

  /** functions are global, so the test leaves the body scope for the insert */
  Symbol* DefineFunc(const char* name, DataType ret, const Params& params) {
    symtable_leave_func(table_);
    Symbol* sym = nullptr;
    EXPECT_EQ(symtable_insert_func(table_, name, ret, false, &sym), ERR_OK);
    SetParams(sym, params);
    EXPECT_EQ(symtable_enter_func(table_, test_func_), ERR_OK);
    return sym;
  }

  Symbol* DefineExt(DataType recv_type, const char* name, DataType ret, const Params& params) {
    symtable_leave_func(table_);
    Symbol* sym = nullptr;
    EXPECT_EQ(symtable_add_ext(table_, "value", recv_type, name, ret, &sym), ERR_OK);
    SetParams(sym, params);
    EXPECT_EQ(symtable_enter_func(table_, test_func_), ERR_OK);
    return sym;
  }

  // ---- analysis helpers ----

  /** runs the analysis, the tree is freed in TearDown() */
  ErrorCode Analyze(ExprNode* root) {
    roots_.push_back(root);
    return expression_semantic(root, table_);
  }

  void ExpectType(ExprNode* root, DataType expected) {
    ASSERT_NE(root, nullptr);
    EXPECT_EQ(Analyze(root), ERR_OK);
    EXPECT_EQ(root->type, expected);
  }

  void ExpectError(ExprNode* root, ErrorCode expected) {
    ASSERT_NE(root, nullptr);
    EXPECT_EQ(Analyze(root), expected);
  }

  /** expects the analysis to fail, any error code (the spec does not pin it down) */
  void ExpectAnyError(ExprNode* root) {
    ASSERT_NE(root, nullptr);
    EXPECT_NE(Analyze(root), ERR_OK);
  }

  SymTable* table_ = nullptr;
  Symbol* test_func_ = nullptr;
  std::vector<ExprNode*> roots_;
};

// ================================================================= BOOLTHEN

TEST_F(ExpressionSemanticExtTest, BooleanLiteralIsBoolean) {
  ExpectType(Bool(true), TYPE_BOOLEAN);
  ExpectType(Bool(false), TYPE_BOOLEAN);
}

TEST_F(ExpressionSemanticExtTest, BooleanVariableKeepsItsType) {
  DefineVar("flag", TYPE_BOOLEAN);
  ExpectType(Var("flag"), TYPE_BOOLEAN);
}

TEST_F(ExpressionSemanticExtTest, NegationOfBooleanIsBoolean) {
  ExpectType(Not(Bool()), TYPE_BOOLEAN);
  ExpectType(Not(Not(Bool())), TYPE_BOOLEAN);
  ExpectType(Not(Bin(OP_LT, Int(1), Int(2))), TYPE_BOOLEAN);
}

TEST_F(ExpressionSemanticExtTest, NegationOfNonBooleanIsError6) {
  ExpectError(Not(Int(1)), ERR_TYPE);
  ExpectError(Not(Dbl(1.0)), ERR_TYPE);
  ExpectError(Not(Str("a")), ERR_TYPE);
  ExpectError(Not(Unit()), ERR_TYPE);
}

TEST_F(ExpressionSemanticExtTest, UnaryMinusOnBooleanIsError6) {
  ExpectError(Neg(Bool()), ERR_TYPE);
}

TEST_F(ExpressionSemanticExtTest, AndOrOnBooleansIsBoolean) {
  for (Operator op : kLogicalOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectType(Bin(op, Bool(), Bool()), TYPE_BOOLEAN);
  }
}

TEST_F(ExpressionSemanticExtTest, AndOrOnNonBooleansIsError6) {
  for (Operator op : kLogicalOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectError(Bin(op, Int(1), Bool()), ERR_TYPE);
    ExpectError(Bin(op, Bool(), Str("a")), ERR_TYPE);
    ExpectError(Bin(op, Int(1), Int(2)), ERR_TYPE);
    ExpectError(Bin(op, Unit(), Unit()), ERR_TYPE);
  }
}

TEST_F(ExpressionSemanticExtTest, AndOrOverComparisons) {
  // 1 < 2 && 3 == 3 || !(4 > 5)
  ExprNode* left = Bin(OP_AND, Bin(OP_LT, Int(1), Int(2)), Bin(OP_EQ, Int(3), Int(3)));
  ExprNode* right = Not(Bin(OP_GT, Int(4), Int(5)));
  ExpectType(Bin(OP_OR, left, right), TYPE_BOOLEAN);
}

TEST_F(ExpressionSemanticExtTest, BooleansCanBeComparedForEquality) {
  for (Operator op : kEqualityOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectType(Bin(op, Bool(), Bool()), TYPE_BOOLEAN);
    ExpectType(Bin(op, Bin(OP_LT, Int(1), Int(2)), Bin(OP_LT, Int(2), Int(3))), TYPE_BOOLEAN);
  }
}

TEST_F(ExpressionSemanticExtTest, BooleanEqualityWithAnotherTypeIsError6) {
  for (Operator op : kEqualityOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectError(Bin(op, Bool(), Int(1)), ERR_TYPE);
    ExpectError(Bin(op, Str("a"), Bool()), ERR_TYPE);
  }
}

TEST_F(ExpressionSemanticExtTest, RelationalOnBooleansIsError6) {
  for (Operator op : kRelationalOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectError(Bin(op, Bool(), Bool()), ERR_TYPE);
  }
}

TEST_F(ExpressionSemanticExtTest, ArithmeticOnBooleansIsError6) {
  for (Operator op : kArithmeticOps) {
    SCOPED_TRACE(static_cast<int>(op));
    ExpectError(Bin(op, Bool(), Bool()), ERR_TYPE);
    ExpectError(Bin(op, Bool(), Int(1)), ERR_TYPE);
  }
}

// ================================================================= FUNEXP

TEST_F(ExpressionSemanticExtTest, CallWithMatchingArgumentIsTypedByReturnType) {
  Symbol* func = DefineFunc("inc", TYPE_INT, Params{{{"n", TYPE_INT}}});
  ExprNode* node = Call("inc", Args{{Int(1)}});
  ExpectType(node, TYPE_INT);
  EXPECT_EQ(node->data.kind_call.sym, func);
}

TEST_F(ExpressionSemanticExtTest, CallReturnTypeCanBeAnyType) {
  DefineFunc("make_s", TYPE_STRING, Params{{{"n", TYPE_INT}}});
  DefineFunc("make_d", TYPE_DOUBLE, Params{{{"n", TYPE_INT}}});
  DefineFunc("make_b", TYPE_BOOLEAN, Params{{{"n", TYPE_INT}}});
  DefineFunc("make_u", TYPE_UNIT, Params{{{"n", TYPE_INT}}});
  ExpectType(Call("make_s", Args{{Int(1)}}), TYPE_STRING);
  ExpectType(Call("make_d", Args{{Int(1)}}), TYPE_DOUBLE);
  ExpectType(Call("make_b", Args{{Int(1)}}), TYPE_BOOLEAN);
  ExpectType(Call("make_u", Args{{Int(1)}}), TYPE_UNIT);
}

TEST_F(ExpressionSemanticExtTest, UndefinedFunctionIsError3) {
  ExpectError(Call("missing", Args{{Int(1)}}), ERR_UNDEF);
}

TEST_F(ExpressionSemanticExtTest, WrongNumberOfArgumentsIsError5) {
  DefineFunc("inc", TYPE_INT, Params{{{"n", TYPE_INT}}});
  ExpectError(Call("inc", Args(1)), ERR_ARGS);
  ExpectError(Call("inc", Args{{Int(1), Int(2)}}), ERR_ARGS);
}

TEST_F(ExpressionSemanticExtTest, WrongArgumentTypeIsError5) {
  DefineFunc("inc", TYPE_INT, Params{{{"n", TYPE_INT}}});
  ExpectError(Call("inc", Args{{Str("a")}}), ERR_ARGS);
  ExpectError(Call("inc", Args{{Dbl(1.0)}}), ERR_ARGS);  // no implicit Double -> Int
  ExpectError(Call("inc", Args{{Unit()}}), ERR_ARGS);
}

TEST_F(ExpressionSemanticExtTest, IntArgumentIsConvertedForDoubleParameter) {
  DefineFunc("half", TYPE_DOUBLE, Params{{{"x", TYPE_DOUBLE}}});
  ExprNode* node = Call("half", Args{{Int(3)}});
  ExpectType(node, TYPE_DOUBLE);
  EXPECT_EQ(node->data.kind_call.arg_lists[0].arguments[0]->kind, KIND_INT_TO_DOUBLE);
}

TEST_F(ExpressionSemanticExtTest, AnyParameterAcceptsEveryValueType) {
  DefineFunc("sink", TYPE_UNIT, Params{{{"value", TYPE_ANY}}});
  ExpectType(Call("sink", Args{{Int(1)}}), TYPE_UNIT);
  ExpectType(Call("sink", Args{{Dbl(1.0)}}), TYPE_UNIT);
  ExpectType(Call("sink", Args{{Str("a")}}), TYPE_UNIT);
  ExpectType(Call("sink", Args{{Bool()}}), TYPE_UNIT);
  ExpectType(Call("sink", Args{{Unit()}}), TYPE_UNIT);
}

TEST_F(ExpressionSemanticExtTest, SeveralParametersAreCheckedInOrder) {
  DefineFunc("mix", TYPE_STRING, Params{{{"a", TYPE_INT}, {"b", TYPE_STRING}, {"c", TYPE_DOUBLE}}});
  ExpectType(Call("mix", Args{{Int(1), Str("a"), Dbl(1.0)}}), TYPE_STRING);
  ExpectError(Call("mix", Args{{Str("a"), Int(1), Dbl(1.0)}}), ERR_ARGS);
  ExpectError(Call("mix", Args{{Int(1), Str("a")}}), ERR_ARGS);
}

TEST_F(ExpressionSemanticExtTest, CallsCanBeNestedInsideExpressions) {
  // inc(inc(1) + 2) * 3
  DefineFunc("inc", TYPE_INT, Params{{{"n", TYPE_INT}}});
  ExprNode* inner = Call("inc", Args{{Int(1)}});
  ExprNode* outer = Call("inc", Args{{Bin(OP_ADD, inner, Int(2))}});
  ExpectType(Bin(OP_MUL, outer, Int(3)), TYPE_INT);
}

TEST_F(ExpressionSemanticExtTest, CallResultParticipatesInTypeChecks) {
  DefineFunc("inc", TYPE_INT, Params{{{"n", TYPE_INT}}});
  DefineFunc("half", TYPE_DOUBLE, Params{{{"x", TYPE_DOUBLE}}});
  ExpectError(Bin(OP_ADD, Call("inc", Args{{Int(1)}}), Str("a")), ERR_TYPE);
  ExprNode* mixed = Bin(OP_ADD, Call("inc", Args{{Int(1)}}), Call("half", Args{{Dbl(1.0)}}));
  ExpectType(mixed, TYPE_DOUBLE);
  EXPECT_EQ(mixed->data.kind_binary.left_operand->kind, KIND_INT_TO_DOUBLE);
}

TEST_F(ExpressionSemanticExtTest, ErrorInsideArgumentIsPropagated) {
  DefineFunc("inc", TYPE_INT, Params{{{"n", TYPE_INT}}});
  ExpectError(Call("inc", Args{{Bin(OP_ADD, Int(1), Str("a"))}}), ERR_TYPE);
  ExpectError(Call("inc", Args{{Var("missing")}}), ERR_UNDEF);
}

TEST_F(ExpressionSemanticExtTest, VariableAsArgument) {
  DefineFunc("inc", TYPE_INT, Params{{{"n", TYPE_INT}}});
  DefineVar("x", TYPE_INT);
  ExpectType(Call("inc", Args{{Var("x")}}), TYPE_INT);
}

// ================================================================= PARAMLISTS

TEST_F(ExpressionSemanticExtTest, FunctionWithoutParamListUsedAsIdentifier) {
  // def answer: Int = 42   ->   answer
  Symbol* func = DefineFunc("answer", TYPE_INT, Params());
  ExprNode* node = Var("answer");
  ExpectType(node, TYPE_INT);
  EXPECT_EQ(node->kind, KIND_CALL);  // rewritten, so the generator emits a call
  EXPECT_EQ(node->data.kind_call.sym, func);
  EXPECT_EQ(node->data.kind_call.arg_list_count, 0);
}

TEST_F(ExpressionSemanticExtTest, FunctionWithoutParamListCannotBeCalledWithParens) {
  DefineFunc("answer", TYPE_INT, Params());
  ExpectError(Call("answer", Args(1)), ERR_ARGS);  // answer()
}

TEST_F(ExpressionSemanticExtTest, FunctionWithEmptyListRequiresParens) {
  // def answerWithParens(): Int
  DefineFunc("answerWithParens", TYPE_INT, Params(1));
  ExpectError(Var("answerWithParens"), ERR_ARGS);
  ExpectError(Call("answerWithParens", Args()), ERR_ARGS);
  ExpectType(Call("answerWithParens", Args(1)), TYPE_INT);
}

TEST_F(ExpressionSemanticExtTest, ParamlessFunctionInsideExpressionAndAsArgument) {
  DefineFunc("answer", TYPE_INT, Params());
  DefineFunc("inc", TYPE_INT, Params{{{"n", TYPE_INT}}});
  ExpectType(Bin(OP_ADD, Var("answer"), Int(1)), TYPE_INT);

  ExprNode* node = Call("inc", Args{{Var("answer")}});
  ExpectType(node, TYPE_INT);
  EXPECT_EQ(node->data.kind_call.arg_lists[0].arguments[0]->kind, KIND_CALL);
}

TEST_F(ExpressionSemanticExtTest, UnknownIdentifierIsError3) {
  ExpectError(Var("answer"), ERR_UNDEF);
}

TEST_F(ExpressionSemanticExtTest, MultipleParameterLists) {
  // def add(a: Int)(b: Int)(c: Int): Int
  DefineFunc("add", TYPE_INT, Params{{{"a", TYPE_INT}}, {{"b", TYPE_INT}}, {{"c", TYPE_INT}}});
  ExpectType(Call("add", Args{{Int(1)}, {Int(2)}, {Int(3)}}), TYPE_INT);
}

TEST_F(ExpressionSemanticExtTest, WrongNumberOfArgumentListsIsError5) {
  DefineFunc("add", TYPE_INT, Params{{{"a", TYPE_INT}}, {{"b", TYPE_INT}}, {{"c", TYPE_INT}}});
  ExpectError(Call("add", Args{{Int(1)}, {Int(2)}}), ERR_ARGS);  // partial application
  ExpectError(Call("add", Args{{Int(1), Int(2), Int(3)}}), ERR_ARGS);
  ExpectError(Call("add", Args{{Int(1)}, {Int(2)}, {Int(3)}, {Int(4)}}), ERR_ARGS);
}

TEST_F(ExpressionSemanticExtTest, ArgumentsSplitDifferentlyIsError5) {
  DefineFunc("add", TYPE_INT, Params{{{"a", TYPE_INT}}, {{"b", TYPE_INT}}, {{"c", TYPE_INT}}});
  ExpectError(Call("add", Args{{Int(1), Int(2)}, {}, {Int(3)}}), ERR_ARGS);
}

TEST_F(ExpressionSemanticExtTest, WrongTypeInLaterListIsError5) {
  DefineFunc("add", TYPE_INT, Params{{{"a", TYPE_INT}}, {{"b", TYPE_INT}}, {{"c", TYPE_INT}}});
  ExpectError(Call("add", Args{{Int(1)}, {Int(2)}, {Str("a")}}), ERR_ARGS);
}

TEST_F(ExpressionSemanticExtTest, EmptyListFollowedByNonEmptyList) {
  // def offset()(value: Int): Int
  DefineFunc("offset", TYPE_INT, Params{{}, {{"value", TYPE_INT}}});
  ExpectType(Call("offset", Args{{}, {Int(1)}}), TYPE_INT);
  ExpectError(Call("offset", Args{{Int(1)}}), ERR_ARGS);  // the empty list cannot be omitted
}

TEST_F(ExpressionSemanticExtTest, IntIsConvertedInASecondParameterList) {
  DefineFunc("scale", TYPE_DOUBLE, Params{{{"a", TYPE_INT}}, {{"b", TYPE_DOUBLE}}});
  ExprNode* node = Call("scale", Args{{Int(1)}, {Int(2)}});
  ExpectType(node, TYPE_DOUBLE);
  EXPECT_EQ(node->data.kind_call.arg_lists[0].arguments[0]->kind, KIND_INT);
  EXPECT_EQ(node->data.kind_call.arg_lists[1].arguments[0]->kind, KIND_INT_TO_DOUBLE);
}

// ================================================================= CONTROL (if expression)

TEST_F(ExpressionSemanticExtTest, IfExpressionWithEqualBranchTypes) {
  ExpectType(If(Bin(OP_LT, Int(1), Int(2)), Int(1), Int(2)), TYPE_INT);
  ExpectType(If(Bool(), Str("a"), Str("b")), TYPE_STRING);
  ExpectType(If(Bool(), Bool(), Bin(OP_EQ, Int(1), Int(1))), TYPE_BOOLEAN);
  ExpectType(If(Bool(), Unit(), Unit()), TYPE_UNIT);
}

TEST_F(ExpressionSemanticExtTest, IfExpressionConvertsIntBranchToDouble) {
  ExprNode* then_int = If(Bool(), Int(1), Dbl(2.0));
  ExpectType(then_int, TYPE_DOUBLE);
  EXPECT_EQ(then_int->data.kind_if.then_expr->kind, KIND_INT_TO_DOUBLE);

  ExprNode* else_int = If(Bool(), Dbl(2.0), Int(1));
  ExpectType(else_int, TYPE_DOUBLE);
  EXPECT_EQ(else_int->data.kind_if.else_expr->kind, KIND_INT_TO_DOUBLE);
}

TEST_F(ExpressionSemanticExtTest, IfExpressionWithIncompatibleBranchesIsError6) {
  ExpectError(If(Bool(), Int(1), Str("a")), ERR_TYPE);
  ExpectError(If(Bool(), Bool(), Int(1)), ERR_TYPE);
  ExpectError(If(Bool(), Unit(), Int(1)), ERR_TYPE);
}

TEST_F(ExpressionSemanticExtTest, IfExpressionWithNonBooleanConditionIsError6) {
  ExpectError(If(Int(1), Int(1), Int(2)), ERR_TYPE);
  ExpectError(If(Str("a"), Int(1), Int(2)), ERR_TYPE);
}

TEST_F(ExpressionSemanticExtTest, IfExpressionPropagatesErrorsFromAllParts) {
  ExpectError(If(Var("missing"), Int(1), Int(2)), ERR_UNDEF);
  ExpectError(If(Bool(), Var("missing"), Int(2)), ERR_UNDEF);
  ExpectError(If(Bool(), Int(1), Var("missing")), ERR_UNDEF);
  ExpectError(If(Bool(), Bin(OP_ADD, Int(1), Str("a")), Int(2)), ERR_TYPE);
}

TEST_F(ExpressionSemanticExtTest, NestedAndEmbeddedIfExpressions) {
  ExpectType(If(Bool(), If(Bool(), Int(1), Int(2)), Int(3)), TYPE_INT);
  ExpectType(Bin(OP_ADD, Int(1), If(Bool(), Int(2), Int(3))), TYPE_INT);
}

TEST_F(ExpressionSemanticExtTest, IfExpressionOverVariables) {
  // if x < 0 then 0 - x else x
  DefineVar("x", TYPE_INT);
  ExpectType(If(Bin(OP_LT, Var("x"), Int(0)), Bin(OP_SUB, Int(0), Var("x")), Var("x")), TYPE_INT);
}

// ================================================================= VALMEM

TEST_F(ExpressionSemanticExtTest, ToStringOnEveryValueType) {
  ExprNode* receivers[] = {Int(1), Dbl(1.0), Str("a"), Bool(), Unit()};
  for (ExprNode* receiver : receivers) {
    ExprNode* node = Member(receiver, "toString");
    ExpectType(node, TYPE_STRING);
    EXPECT_EQ(node->data.kind_member.variant, MEMBER_TOSTRING);
  }
}

TEST_F(ExpressionSemanticExtTest, ToIntOnDouble) {
  ExprNode* node = Member(Dbl(1.5), "toInt");
  ExpectType(node, TYPE_INT);
  EXPECT_EQ(node->data.kind_member.variant, MEMBER_TOINT);
}

TEST_F(ExpressionSemanticExtTest, FloorOnDouble) {
  ExprNode* node = Member(Dbl(1.5), "floor");
  ExpectType(node, TYPE_DOUBLE);
  EXPECT_EQ(node->data.kind_member.variant, MEMBER_FLOOR);
}

TEST_F(ExpressionSemanticExtTest, LengthOnString) {
  ExprNode* node = Member(Str("abc"), "length");
  ExpectType(node, TYPE_INT);
  EXPECT_EQ(node->data.kind_member.variant, MEMBER_LENGTH);
}

TEST_F(ExpressionSemanticExtTest, MembersCanBeChained) {
  // number.floor.toInt
  DefineVar("number", TYPE_DOUBLE);
  ExpectType(Member(Member(Var("number"), "floor"), "toInt"), TYPE_INT);
  // "abc".length.toString.length
  ExpectType(Member(Member(Member(Str("abc"), "length"), "toString"), "length"), TYPE_INT);
}

TEST_F(ExpressionSemanticExtTest, MemberOnExpressionAndCallResult) {
  DefineFunc("inc", TYPE_INT, Params{{{"n", TYPE_INT}}});
  ExpectType(Member(Bin(OP_ADD, Dbl(1.5), Int(2)), "toInt"), TYPE_INT);  // (1.5 + 2).toInt
  ExpectType(Member(Call("inc", Args{{Int(1)}}), "toString"), TYPE_STRING);
}

TEST_F(ExpressionSemanticExtTest, BuiltinMembersOnWrongReceiverTypeFail) {
  ExpectAnyError(Member(Int(1), "toInt"));
  ExpectAnyError(Member(Str("a"), "floor"));
  ExpectAnyError(Member(Int(1), "length"));
  ExpectAnyError(Member(Dbl(1.0), "length"));
}

TEST_F(ExpressionSemanticExtTest, BuiltinMembersMustNotHaveParentheses) {
  // the spec writes the members without an argument list; which error code a call with
  // parentheses gets (3 or 5) is not specified, so any error is accepted
  ExpectAnyError(Member(Dbl(1.0), "toInt", Args(1)));
  ExpectAnyError(Member(Str("a"), "length", Args(1)));
  ExpectAnyError(Member(Int(1), "toString", Args(1)));
}

TEST_F(ExpressionSemanticExtTest, UnsupportedMemberFails) {
  ExpectAnyError(Member(Int(1), "foo"));
  ExpectAnyError(Member(Str("a"), "toUpperCase"));
}

TEST_F(ExpressionSemanticExtTest, MemberReceiverErrorIsPropagated) {
  ExpectError(Member(Var("missing"), "toString"), ERR_UNDEF);
  ExpectError(Member(Bin(OP_ADD, Int(1), Str("a")), "toString"), ERR_TYPE);
}

// ================================================================= EXTKW

TEST_F(ExpressionSemanticExtTest, ExtensionWithoutParameterList) {
  // extension (value: Int) def twice: Int   ->   x.twice
  Symbol* ext = DefineExt(TYPE_INT, "twice", TYPE_INT, Params());
  DefineVar("x", TYPE_INT);
  ExprNode* node = Member(Var("x"), "twice");
  ExpectType(node, TYPE_INT);
  EXPECT_EQ(node->data.kind_member.variant, MEMBER_EXTENSION);
  EXPECT_EQ(node->data.kind_member.sym, ext);
}

TEST_F(ExpressionSemanticExtTest, ExtensionWithoutParameterListRejectsParens) {
  DefineExt(TYPE_INT, "twice", TYPE_INT, Params());
  ExpectError(Member(Int(1), "twice", Args(1)), ERR_ARGS);  // x.twice()
}

TEST_F(ExpressionSemanticExtTest, ExtensionWithEmptyListRequiresParens) {
  // def foo(): String   ->   x.foo()
  DefineExt(TYPE_INT, "foo", TYPE_STRING, Params(1));
  ExpectType(Member(Int(1), "foo", Args(1)), TYPE_STRING);
  ExpectError(Member(Int(1), "foo"), ERR_ARGS);  // x.foo
}

TEST_F(ExpressionSemanticExtTest, ExtensionWithOneParameter) {
  // def plus(other: Int): Int   ->   x.plus(12)
  DefineExt(TYPE_INT, "plus", TYPE_INT, Params{{{"other", TYPE_INT}}});
  ExpectType(Member(Int(1), "plus", Args{{Int(12)}}), TYPE_INT);
}

TEST_F(ExpressionSemanticExtTest, ExtensionArgumentErrorsAreError5) {
  DefineExt(TYPE_INT, "plus", TYPE_INT, Params{{{"other", TYPE_INT}}});
  ExpectError(Member(Int(1), "plus", Args{{Str("a")}}), ERR_ARGS);
  ExpectError(Member(Int(1), "plus", Args(1)), ERR_ARGS);
  ExpectError(Member(Int(1), "plus", Args{{Int(1), Int(2)}}), ERR_ARGS);
  ExpectError(Member(Int(1), "plus"), ERR_ARGS);
}

TEST_F(ExpressionSemanticExtTest, ExtensionConvertsIntArgumentToDouble) {
  DefineExt(TYPE_INT, "scaled", TYPE_DOUBLE, Params{{{"factor", TYPE_DOUBLE}}});
  ExprNode* node = Member(Int(1), "scaled", Args{{Int(2)}});
  ExpectType(node, TYPE_DOUBLE);
  EXPECT_EQ(node->data.kind_member.arg_lists[0].arguments[0]->kind, KIND_INT_TO_DOUBLE);
}

TEST_F(ExpressionSemanticExtTest, ExtensionIsBoundToItsReceiverType) {
  DefineExt(TYPE_INT, "twice", TYPE_INT, Params());
  ExpectAnyError(Member(Dbl(1.0), "twice"));
  ExpectAnyError(Member(Str("a"), "twice"));
}

TEST_F(ExpressionSemanticExtTest, SameMethodNameForDifferentReceiverTypes) {
  Symbol* for_int = DefineExt(TYPE_INT, "describe", TYPE_STRING, Params());
  Symbol* for_string = DefineExt(TYPE_STRING, "describe", TYPE_INT, Params());

  ExprNode* on_int = Member(Int(1), "describe");
  ExpectType(on_int, TYPE_STRING);
  EXPECT_EQ(on_int->data.kind_member.sym, for_int);

  ExprNode* on_string = Member(Str("a"), "describe");
  ExpectType(on_string, TYPE_INT);
  EXPECT_EQ(on_string->data.kind_member.sym, for_string);
}

TEST_F(ExpressionSemanticExtTest, ExtensionWithMultipleParameterLists) {
  // EXTKW + PARAMLISTS: x.add(1)(2)
  DefineExt(TYPE_INT, "add", TYPE_INT, Params{{{"a", TYPE_INT}}, {{"b", TYPE_INT}}});
  ExpectType(Member(Int(1), "add", Args{{Int(1)}, {Int(2)}}), TYPE_INT);
  ExpectError(Member(Int(1), "add", Args{{Int(1)}}), ERR_ARGS);
}

TEST_F(ExpressionSemanticExtTest, ExtensionsAndBuiltinMembersCanBeChained) {
  DefineExt(TYPE_INT, "twice", TYPE_INT, Params());
  ExpectType(Member(Member(Int(1), "twice"), "twice"), TYPE_INT);
  ExpectType(Member(Member(Member(Int(1), "twice"), "toString"), "length"), TYPE_INT);
}

TEST_F(ExpressionSemanticExtTest, ExtensionReceiverErrorIsPropagated) {
  DefineExt(TYPE_INT, "twice", TYPE_INT, Params());
  ExpectError(Member(Var("missing"), "twice"), ERR_UNDEF);
}

TEST_F(ExpressionSemanticExtTest, ExtensionMayReuseBuiltinMemberNameForOtherType) {
  // extension (value: String) def toInt: Int   ->   "12".toInt
  // toInt is a builtin member only of Double, so for String the extension method must be found
  Symbol* ext = DefineExt(TYPE_STRING, "toInt", TYPE_INT, Params());
  ExprNode* node = Member(Str("12"), "toInt");
  ExpectType(node, TYPE_INT);
  EXPECT_EQ(node->data.kind_member.variant, MEMBER_EXTENSION);
  EXPECT_EQ(node->data.kind_member.sym, ext);
}

// ================================================================= INTERPOLATEDS

TEST_F(ExpressionSemanticExtTest, InterpolatedStringIsString) {
  ExpectType(Interp({Str("a"), Int(1), Dbl(1.5), Bool(), Unit()}), TYPE_STRING);
}

TEST_F(ExpressionSemanticExtTest, EmptyInterpolatedStringIsString) {
  ExpectType(Interp({}), TYPE_STRING);
}

TEST_F(ExpressionSemanticExtTest, InterpolatedStringWithVariablesAndExpressions) {
  // s"$name${n + 1} costs"
  DefineVar("name", TYPE_STRING);
  DefineVar("n", TYPE_INT);
  ExpectType(Interp({Var("name"), Bin(OP_ADD, Var("n"), Int(1)), Str(" costs")}), TYPE_STRING);
}

TEST_F(ExpressionSemanticExtTest, InterpolatedStringWithCallsAndMembers) {
  DefineFunc("inc", TYPE_INT, Params{{{"n", TYPE_INT}}});
  DefineFunc("answer", TYPE_INT, Params());
  ExprNode* node = Interp({Call("inc", Args{{Int(1)}}), Var("answer"), Member(Dbl(1.5), "toInt")});
  ExpectType(node, TYPE_STRING);
}

TEST_F(ExpressionSemanticExtTest, InterpolatedStringsCanBeNested) {
  ExpectType(Interp({Str("a"), Interp({Int(1)})}), TYPE_STRING);
}

TEST_F(ExpressionSemanticExtTest, InterpolatedStringPropagatesErrorsFromParts) {
  ExpectError(Interp({Str("a"), Var("missing")}), ERR_UNDEF);
  ExpectError(Interp({Bin(OP_ADD, Int(1), Str("a"))}), ERR_TYPE);
}

TEST_F(ExpressionSemanticExtTest, InterpolatedStringBehavesLikeAString) {
  ExpectType(Bin(OP_ADD, Interp({Int(1)}), Str("a")), TYPE_STRING);
  ExpectError(Bin(OP_ADD, Interp({Int(1)}), Int(1)), ERR_TYPE);
}

}  // namespace