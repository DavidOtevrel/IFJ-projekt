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

TEST(SymTableLifeCycleTest, CreateTable) {
  SymTable* table = nullptr;
  EXPECT_EQ(symtable_create(&table), ERR_OK);
  ASSERT_NE(table, nullptr);
}

/* these only work after create, destroy, insert and lookup are all implemented */
// TEST(SymTableLifecycleTest, CreateReturnsEmptyTable) {
//   SymTable* table = nullptr;

//   EXPECT_EQ(symtable_create(&table), ERR_OK);
//   ASSERT_NE(table, nullptr);

//   Symbol* symbol = nullptr;
//   EXPECT_EQ(symtable_lookup(table, SYM_VAR, "missing", &symbol), ERR_UNDEF);

//   symtable_destroy(table);
// }

// TEST(SymTableLifecycleTest, DestroyEmptyTable) {}

// TEST_F(SymTableTest, InsertReturnsInitializedVariableSymbol) {
//   Symbol* inserted = nullptr;

//   ASSERT_EQ(symtable_insert(table, SYM_VAR, "counter", &inserted), ERR_OK);
//   ASSERT_NE(inserted, nullptr);
//   EXPECT_EQ(inserted->kind, SYM_VAR);
//   ASSERT_NE(inserted->name, nullptr);
//   EXPECT_STREQ(inserted->name, "counter");
// }

// TEST_F(SymTableTest, InsertReturnsInitializedFunctionSymbol) {
//   Symbol* inserted = nullptr;

//   ASSERT_EQ(symtable_insert(table, SYM_FUNC, "compute", &inserted), ERR_OK);
//   ASSERT_NE(inserted, nullptr);
//   EXPECT_EQ(inserted->kind, SYM_FUNC);
//   ASSERT_NE(inserted->name, nullptr);
//   EXPECT_STREQ(inserted->name, "compute");
// }

// TEST_F(SymTableTest, InsertCopiesTheName) {
//   char name[] = "temporary";
//   Symbol* inserted = nullptr;

//   ASSERT_EQ(symtable_insert(table, SYM_VAR, name, &inserted), ERR_OK);
//   name[0] = 'X';

//   ASSERT_NE(inserted, nullptr);
//   EXPECT_STREQ(inserted->name, "temporary");
// }

// TEST_F(SymTableTest, LookupFindsInsertedSymbolAndReturnsSamePointer) {
//   Symbol* inserted = nullptr;
//   Symbol* found = nullptr;

//   ASSERT_EQ(symtable_insert(table, SYM_VAR, "value", &inserted), ERR_OK);
//   ASSERT_EQ(symtable_lookup(table, SYM_VAR, "value", &found), ERR_OK);

//   EXPECT_EQ(found, inserted);
// }

// TEST_F(SymTableTest, LookupDistinguishesSymbolKind) {
//   Symbol* variable = nullptr;
//   Symbol* function = nullptr;
//   Symbol* found = nullptr;

//   ASSERT_EQ(symtable_insert(table, SYM_VAR, "same_name", &variable), ERR_OK);
//   ASSERT_EQ(symtable_insert(table, SYM_FUNC, "same_name", &function), ERR_OK);

//   ASSERT_EQ(symtable_lookup(table, SYM_VAR, "same_name", &found), ERR_OK);
//   EXPECT_EQ(found, variable);
//   ASSERT_EQ(symtable_lookup(table, SYM_FUNC, "same_name", &found), ERR_OK);
//   EXPECT_EQ(found, function);
// }

// TEST_F(SymTableTest, DuplicateSymbolIsRejected) {
//   Symbol* first = nullptr;
//   Symbol* second = nullptr;

//   ASSERT_EQ(symtable_insert(table, SYM_VAR, "duplicate", &first), ERR_OK);
//   EXPECT_EQ(symtable_insert(table, SYM_VAR, "duplicate", &second), ERR_REDEF);

//   Symbol* found = nullptr;
//   ASSERT_EQ(symtable_lookup(table, SYM_VAR, "duplicate", &found), ERR_OK);
//   EXPECT_EQ(found, first);
//   EXPECT_NE(second, first);
// }

// TEST_F(SymTableTest, LookupReturnsUndefinedForUnknownName) {
//   Symbol* found = nullptr;

//   EXPECT_EQ(symtable_lookup(table, SYM_VAR, "unknown", &found), ERR_UNDEF);
// }

// TEST_F(SymTableTest, LookupReturnsUndefinedForWrongKind) {
//   Symbol* inserted = nullptr;
//   Symbol* found = nullptr;

//   ASSERT_EQ(symtable_insert(table, SYM_VAR, "only_variable", &inserted), ERR_OK);
//   EXPECT_EQ(symtable_lookup(table, SYM_FUNC, "only_variable", &found), ERR_UNDEF);
// }

// TEST_F(SymTableTest, LookupFindsManySymbolsAfterCollisionsAndGrowth) {
//   constexpr int symbol_count = 32;
//   char name[32];

//   for (int index = 0; index < symbol_count; ++index) {
//     std::snprintf(name, sizeof(name), "item_%d", index);
//     Symbol* inserted = nullptr;
//     ASSERT_EQ(symtable_insert(table, SYM_VAR, name, &inserted), ERR_OK);
//     ASSERT_NE(inserted, nullptr);
//   }

//   for (int index = 0; index < symbol_count; ++index) {
//     std::snprintf(name, sizeof(name), "item_%d", index);
//     Symbol* found = nullptr;
//     ASSERT_EQ(symtable_lookup(table, SYM_VAR, name, &found), ERR_OK);
//     ASSERT_NE(found, nullptr);
//     EXPECT_STREQ(found->name, name);
//   }
// }