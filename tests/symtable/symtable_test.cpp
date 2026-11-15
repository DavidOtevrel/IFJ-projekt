#include <gtest/gtest.h>

#include <cstdio>

extern "C" {
#include "symtable.h"
}

class SymTableTest : public ::testing::Test {
 protected:
  SymTable* table = nullptr;

  void SetUp() override {
    ASSERT_EQ(symtable_create(&table), ERR_OK);
    ASSERT_NE(table, nullptr);
  }

  void TearDown() override { symtable_destroy(table); }
};

/* ======== Lifecycle (create/destroy) ======== */
TEST(SymTableLifeCycleTest, CreateTable) {
  SymTable* table = nullptr;
  EXPECT_EQ(symtable_create(&table), ERR_OK);
  ASSERT_NE(table, nullptr);
  symtable_destroy(table);
}

TEST(SymTableLifeCycleTest, RejectsNullCreateOutput) {
  EXPECT_EQ(symtable_create(nullptr), ERR_INTERNAL);
}

TEST(SymTableLifeCycleTest, DestroyAcceptsNull) { symtable_destroy(nullptr); }

TEST(SymTableLifeCycleTest, CreateReturnsEmptyTable) {
  SymTable* table = nullptr;

  EXPECT_EQ(symtable_create(&table), ERR_OK);
  ASSERT_NE(table, nullptr);

  Symbol* symbol = nullptr;
  EXPECT_EQ(symtable_lookup_func(table, "missing", &symbol), ERR_UNDEF);

  symtable_destroy(table);
}

/* ======== insert+lookup ======== */
TEST_F(SymTableTest, InsertReturnsInitializedVariableSymbol) {
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "counter", TYPE_DOUBLE, true, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  EXPECT_EQ(inserted->kind, SYM_VAR);
  ASSERT_NE(inserted->name, nullptr);
  EXPECT_STREQ(inserted->name, "counter");
  EXPECT_EQ(inserted->data.var.type, TYPE_DOUBLE);
  EXPECT_TRUE(inserted->data.var.is_mutable);
  EXPECT_FALSE(inserted->data.var.is_param);
  EXPECT_GT(inserted->data.var.unique_id, 0);
}

TEST_F(SymTableTest, InsertReturnsInitializedFunctionSymbol) {
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "compute", TYPE_INT, false, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  EXPECT_EQ(inserted->kind, SYM_FUNC);
  ASSERT_NE(inserted->name, nullptr);
  EXPECT_STREQ(inserted->name, "compute");
  EXPECT_EQ(inserted->data.func.return_type, TYPE_INT);
  EXPECT_TRUE(inserted->data.func.return_explicit);
  EXPECT_FALSE(inserted->data.func.is_main);
  EXPECT_EQ(inserted->data.func.builtin, BI_NONE);
  EXPECT_STREQ(inserted->data.func.label, "fn$compute");
}

TEST_F(SymTableTest, InsertedMainFunctionGetsMainLabel) {
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "entry_point", TYPE_UNIT, true, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  EXPECT_TRUE(inserted->data.func.is_main);
  EXPECT_TRUE(inserted->data.func.return_explicit);
  EXPECT_STREQ(inserted->data.func.label, "$main");
}

TEST_F(SymTableTest, InsertedFunctionImplicitReturnIsNotExplicit) {
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "infer", TYPE_UNKNOWN, false, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  EXPECT_EQ(inserted->data.func.return_type, TYPE_UNKNOWN);
  EXPECT_FALSE(inserted->data.func.return_explicit);
}

TEST_F(SymTableTest, InsertCopiesTheName) {
  char name[] = "temporary";
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, name, TYPE_UNKNOWN, false, &inserted), ERR_OK);
  name[0] = 'X';

  ASSERT_NE(inserted, nullptr);
  EXPECT_STREQ(inserted->name, "temporary");
}

TEST_F(SymTableTest, InsertReturnsRedefForDuplicate) {
  Symbol* first = nullptr;
  Symbol* second = nullptr;

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "duplicate", TYPE_UNKNOWN, false, &first), ERR_OK);
  EXPECT_EQ(symtable_insert_var(table, "duplicate", TYPE_UNKNOWN, false, &second), ERR_REDEF);
  EXPECT_EQ(second, nullptr);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "duplicate", &found), ERR_OK);
  EXPECT_EQ(found, first);
  EXPECT_NE(second, first);
}

TEST_F(SymTableTest, LookupFindsInsertedSymbolAndReturnsSamePointer) {
  Symbol* inserted = nullptr;
  Symbol* found = nullptr;

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "value", TYPE_UNKNOWN, false, &inserted), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);

  EXPECT_EQ(found, inserted);
}

TEST_F(SymTableTest, VariablesAndFunctionsHaveSeparateNamespaces) {
  Symbol* variable = nullptr;
  Symbol* function = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "same_name", TYPE_UNKNOWN, false, &function), ERR_OK);
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "same_name", TYPE_UNKNOWN, false, &variable), ERR_OK);

  Symbol* found_var = nullptr;
  Symbol* found_func = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "same_name", &found_var), ERR_OK);
  ASSERT_EQ(symtable_lookup_func(table, "same_name", &found_func), ERR_OK);
  EXPECT_EQ(found_var, variable);
  EXPECT_EQ(found_func, function);
}

TEST_F(SymTableTest, LookupReturnsUndefinedForUnknownName) {
  Symbol* found = nullptr;

  EXPECT_EQ(symtable_lookup_var(table, "unknown", &found), ERR_UNDEF);
  EXPECT_EQ(found, nullptr);
}

TEST_F(SymTableTest, EmptyNamesCanBeInsertedAndLookedUp) {
  Symbol* inserted = nullptr;
  Symbol* found = nullptr;

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "", TYPE_STRING, false, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  ASSERT_EQ(symtable_lookup_var(table, "", &found), ERR_OK);
  EXPECT_EQ(found, inserted);
  EXPECT_STREQ(found->name, "");
}

TEST_F(SymTableTest, OptionalOutputSymbolCanBeOmitted) {
  EXPECT_EQ(symtable_insert_func(table, "without_output_func", TYPE_UNIT, false, nullptr), ERR_OK);

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  EXPECT_EQ(symtable_insert_var(table, "without_output", TYPE_BOOLEAN, false, nullptr), ERR_OK);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "without_output", &found), ERR_OK);
  ASSERT_NE(found, nullptr);
  EXPECT_EQ(found->kind, SYM_VAR);
}

TEST_F(SymTableTest, RejectsInvalidArguments) {
  Symbol* symbol = nullptr;

  EXPECT_EQ(symtable_insert_var(nullptr, "name", TYPE_INT, false, &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_insert_var(table, nullptr, TYPE_INT, false, &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_insert_func(nullptr, "name", TYPE_INT, false, &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_insert_func(table, nullptr, TYPE_INT, false, &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_lookup_var(nullptr, "name", &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_lookup_var(table, nullptr, &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_lookup_var(table, "name", nullptr), ERR_UNDEF);
  EXPECT_EQ(symtable_lookup_func(nullptr, "name", &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_lookup_func(table, nullptr, &symbol), ERR_INTERNAL);
  EXPECT_EQ(symtable_lookup_func(table, "name", nullptr), ERR_UNDEF);
}

TEST_F(SymTableTest, LookupFindsManySymbolsAfterCollisionsAndGrowth) {
  constexpr int symbol_count = 32;
  char name[32];

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  for (int index = 0; index < symbol_count; ++index) {
    std::snprintf(name, sizeof(name), "item_%d", index);
    Symbol* inserted = nullptr;
    ASSERT_EQ(symtable_insert_var(table, name, TYPE_UNKNOWN, false, &inserted), ERR_OK);
    ASSERT_NE(inserted, nullptr);
  }

  for (int index = 0; index < symbol_count; ++index) {
    std::snprintf(name, sizeof(name), "item_%d", index);
    Symbol* found = nullptr;
    ASSERT_EQ(symtable_lookup_var(table, name, &found), ERR_OK);
    ASSERT_NE(found, nullptr);
    EXPECT_STREQ(found->name, name);
  }
}

/* ======== paramlists+params ======== */
TEST_F(SymTableTest, FunctionParameterListsStartEmptyAndCanBeAdded) {
  Symbol* function = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "overloaded", TYPE_UNIT, false, &function), ERR_OK);

  ASSERT_EQ(symtable_func_add_param_list(function), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(function), ERR_OK);

  ASSERT_EQ(function->data.func.list_count, 2);
  EXPECT_GE(function->data.func.list_capacity, function->data.func.list_count);
  EXPECT_EQ(function->data.func.lists[0].param_count, 0);
  EXPECT_EQ(function->data.func.lists[1].param_count, 0);
  EXPECT_EQ(function->data.func.lists[0].params, nullptr);
  EXPECT_EQ(function->data.func.lists[1].params, nullptr);
}

TEST_F(SymTableTest, FunctionParametersAreAppendedToLatestListAndNamesAreCopied) {
  Symbol* function = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "overloaded", TYPE_UNIT, false, &function), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(function), ERR_OK);

  char first_name[] = "first";
  ASSERT_EQ(symtable_func_add_param(function, first_name, TYPE_INT), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(function, "second", TYPE_STRING), ERR_OK);
  first_name[0] = 'X';

  ASSERT_EQ(symtable_func_add_param_list(function), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(function, "alternative", TYPE_BOOLEAN), ERR_OK);

  ASSERT_EQ(function->data.func.lists[0].param_count, 2);
  ASSERT_EQ(function->data.func.lists[1].param_count, 1);
  EXPECT_STREQ(function->data.func.lists[0].params[0].name, "first");
  EXPECT_EQ(function->data.func.lists[0].params[0].type, TYPE_INT);
  EXPECT_STREQ(function->data.func.lists[0].params[1].name, "second");
  EXPECT_EQ(function->data.func.lists[0].params[1].type, TYPE_STRING);
  EXPECT_STREQ(function->data.func.lists[1].params[0].name, "alternative");
  EXPECT_EQ(function->data.func.lists[1].params[0].type, TYPE_BOOLEAN);

  EXPECT_EQ(symtable_func_add_param(function, "first", TYPE_DOUBLE), ERR_REDEF);
  EXPECT_EQ(function->data.func.lists[0].param_count, 2);
  EXPECT_EQ(function->data.func.lists[1].param_count, 1);
}

/* ======== scopes ======== */
TEST_F(SymTableTest, RejectsGlobalVariableInsertionAndGlobalScopePop) {
  Symbol* inserted = nullptr;
  EXPECT_EQ(symtable_insert_var(table, "global_var", TYPE_INT, false, &inserted), ERR_INTERNAL);
  EXPECT_EQ(inserted, nullptr);
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);
}

TEST_F(SymTableTest, RejectsFunctionInsertionOutsideGlobalScope) {
  Symbol* inserted = nullptr;
  ASSERT_EQ(symtable_insert_func(table, "global_func", TYPE_UNIT, false, &inserted), ERR_OK);

  inserted = nullptr;
  EXPECT_EQ(symtable_scope_push(table), ERR_OK);
  EXPECT_EQ(symtable_insert_func(table, "nested_func", TYPE_UNIT, false, &inserted), ERR_INTERNAL);
  EXPECT_EQ(inserted, nullptr);
  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);
}

TEST_F(SymTableTest, ScopePushAndPopControlVariableVisibility) {
  Symbol* outer = nullptr;
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "value", TYPE_INT, false, &outer), ERR_OK);

  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  Symbol* inner = nullptr;
  ASSERT_EQ(symtable_insert_var(table, "value", TYPE_DOUBLE, true, &inner), ERR_OK);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);
  EXPECT_EQ(found, inner);

  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);
  ASSERT_EQ(symtable_lookup_var(table, "value", &found), ERR_OK);
  EXPECT_EQ(found, outer);

  ASSERT_EQ(symtable_scope_pop(table), ERR_OK);
  EXPECT_EQ(symtable_scope_pop(table), ERR_INTERNAL);
}

/* ======== simulated usage+dump ======== */
TEST_F(SymTableTest, SymtableDump) {
  /*
 * import ifj26.*
 *
 * def reverse(text: String): String =
 *   // <--- Scope [1] snapshot
 *   val length = strLength(text)
 *   var index = length - 1
 *   var result = ""
 *   while index >= 0 do
 *     val code = ord(text, index)
 *     val character = chr(code)
 *     // <--- Scope [2] snapshot
 *     result = result + character
 *     index = index - 1
 *   result
 *
 * def halfLength(length: Int): Double = length / 2.0
 *
 * def factorialIterative(n: Int): Int =
 *   var result = 1
 *   var i: Int = 2
 *   while i <= n do
 *     result = result * i
 *     i = i + 1
 *   result
 *
 * def answer: Int =
 *   print("answer\n")
 *   40
 *
 * def add(left: Int)(middle: Int)(right: Int): Int = left + middle + right
 *
 * def offset()(value: Int): Int = value + 1
 *
 * @main def stringsExample(): Unit =
 *   val raw = readLine()
 *   val backwards = reverse(raw)
 *   print(backwards)
 */
  Symbol* ret = nullptr;

  // 1) Global Scope
  // @main def stringsExample(): Unit =
  ASSERT_EQ(symtable_insert_func(table, "stringsExample", TYPE_UNIT, true, &ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);

  // def reverse(text: String): String =
  ASSERT_EQ(symtable_insert_func(table, "reverse", TYPE_STRING, false, &ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ret, "text", TYPE_STRING), ERR_OK);

  // def halfLength(length: Int): Double =
  ASSERT_EQ(symtable_insert_func(table, "halfLength", TYPE_DOUBLE, false, &ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ret, "length", TYPE_INT), ERR_OK);

  // def factorialIterative(n: Int): Int =
  ASSERT_EQ(symtable_insert_func(table, "factorialIterative", TYPE_INT, false, &ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ret, "n", TYPE_INT), ERR_OK);

  // def answer: Int =
  ASSERT_EQ(symtable_insert_func(table, "answer", TYPE_INT, false, &ret), ERR_OK);

  // def add(left: Int)(middle: Int)(right: Int): Int =
  ASSERT_EQ(symtable_insert_func(table, "add", TYPE_INT, false, &ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ret, "left", TYPE_INT), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ret, "middle", TYPE_INT), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ret, "right", TYPE_INT), ERR_OK);

  // def offset()(value: Int): Int =
  ASSERT_EQ(symtable_insert_func(table, "offset", TYPE_INT, false, &ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param_list(ret), ERR_OK);
  ASSERT_EQ(symtable_func_add_param(ret, "value", TYPE_INT), ERR_OK);

  // 2) Local Scope [1]: body of def reverse
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  // param text: String should be inserted by enter_func()!!!
  ASSERT_EQ(symtable_insert_var(table, "text", TYPE_STRING, false, &ret), ERR_OK);
  ret->data.var.is_param = true;  // assigned by enter_func() inserting the variable
  ASSERT_EQ(symtable_insert_var(table, "length", TYPE_INT, false, &ret), ERR_OK);    // val length
  ASSERT_EQ(symtable_insert_var(table, "index", TYPE_INT, true, &ret), ERR_OK);      // var index
  ASSERT_EQ(symtable_insert_var(table, "result", TYPE_STRING, true, &ret), ERR_OK);  // var result

  // 3) Local Scope [2]: nested while loop in def reverse
  ASSERT_EQ(symtable_scope_push(table), ERR_OK);
  ASSERT_EQ(symtable_insert_var(table, "code", TYPE_INT, false, &ret), ERR_OK);  // val code
  ASSERT_EQ(symtable_insert_var(table, "character", TYPE_STRING, false, &ret),
            ERR_OK);  // val character

  symtable_dump(table);
}