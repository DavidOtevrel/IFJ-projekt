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

TEST(SymTableLifecycleTest, CreateReturnsEmptyTable) {
  SymTable* table = nullptr;

  EXPECT_EQ(symtable_create(&table), ERR_OK);
  ASSERT_NE(table, nullptr);

  Symbol* symbol = nullptr;
  EXPECT_EQ(symtable_lookup(table, "missing", &symbol), ERR_UNDEF);

  symtable_destroy(table);
}

TEST_F(SymTableTest, InsertReturnsInitializedVariableSymbol) {
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_insert_var(table, "counter", TYPE_UNKNOWN, false, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  EXPECT_EQ(inserted->kind, SYM_VAR);
  ASSERT_NE(inserted->name, nullptr);
  EXPECT_STREQ(inserted->name, "counter");
}

TEST_F(SymTableTest, InsertReturnsInitializedFunctionSymbol) {
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_insert_func(table, "compute", TYPE_UNKNOWN, false, &inserted), ERR_OK);
  ASSERT_NE(inserted, nullptr);
  EXPECT_EQ(inserted->kind, SYM_FUNC);
  ASSERT_NE(inserted->name, nullptr);
  EXPECT_STREQ(inserted->name, "compute");
}

TEST_F(SymTableTest, InsertCopiesTheName) {
  char name[] = "temporary";
  Symbol* inserted = nullptr;

  ASSERT_EQ(symtable_insert_var(table, name, TYPE_UNKNOWN, false, &inserted), ERR_OK);
  name[0] = 'X';

  ASSERT_NE(inserted, nullptr);
  EXPECT_STREQ(inserted->name, "temporary");
}

TEST_F(SymTableTest, DuplicateSymbolIsRejected) {
  Symbol* first = nullptr;
  Symbol* second = nullptr;

  ASSERT_EQ(symtable_insert_var(table, "duplicate", TYPE_UNKNOWN, false, &first), ERR_OK);
  EXPECT_EQ(symtable_insert_var(table, "duplicate", TYPE_UNKNOWN, false, &second), ERR_REDEF);

  Symbol* found = nullptr;
  ASSERT_EQ(symtable_lookup(table, "duplicate", &found), ERR_OK);
  EXPECT_EQ(found, first);
  EXPECT_NE(second, first);
}

TEST_F(SymTableTest, LookupFindsInsertedSymbolAndReturnsSamePointer) {
  Symbol* inserted = nullptr;
  Symbol* found = nullptr;

  ASSERT_EQ(symtable_insert_var(table, "value", TYPE_UNKNOWN, false, &inserted), ERR_OK);
  ASSERT_EQ(symtable_lookup(table, "value", &found), ERR_OK);

  EXPECT_EQ(found, inserted);
}

TEST_F(SymTableTest, InsertSharedNamespace) {
  Symbol* variable = nullptr;
  Symbol* function = nullptr;
  Symbol* found = nullptr;

  ASSERT_EQ(symtable_insert_var(table, "same_name", TYPE_UNKNOWN, false, &variable), ERR_OK);
  ASSERT_EQ(symtable_insert_func(table, "same_name", TYPE_UNKNOWN, false, &function), ERR_REDEF);

  ASSERT_EQ(symtable_lookup(table, "same_name", &found), ERR_OK);
  EXPECT_EQ(found, variable);
  EXPECT_EQ(found->kind, SYM_VAR);
  EXPECT_NE(found, function);
}

TEST_F(SymTableTest, LookupReturnsUndefinedForUnknownName) {
  Symbol* found = nullptr;

  EXPECT_EQ(symtable_lookup(table, "unknown", &found), ERR_UNDEF);
}

TEST_F(SymTableTest, LookupFindsManySymbolsAfterCollisionsAndGrowth) {
  constexpr int symbol_count = 32;
  char name[32];

  for (int index = 0; index < symbol_count; ++index) {
    std::snprintf(name, sizeof(name), "item_%d", index);
    Symbol* inserted = nullptr;
    ASSERT_EQ(symtable_insert_var(table, name, TYPE_UNKNOWN, false, &inserted), ERR_OK);
    ASSERT_NE(inserted, nullptr);
  }

  for (int index = 0; index < symbol_count; ++index) {
    std::snprintf(name, sizeof(name), "item_%d", index);
    Symbol* found = nullptr;
    ASSERT_EQ(symtable_lookup(table, name, &found), ERR_OK);
    ASSERT_NE(found, nullptr);
    EXPECT_STREQ(found->name, name);
  }
}

TEST_F(SymTableTest, SymtableDump) {
  constexpr DataType types[] = {TYPE_UNKNOWN, TYPE_INT,     TYPE_DOUBLE, TYPE_STRING,
                                TYPE_UNIT,    TYPE_BOOLEAN, TYPE_ANY};
  constexpr int type_count = sizeof(types) / sizeof(types[0]);
  char name[32];
  Symbol* ret = nullptr;

  for (int i = 0; i < 10; i++) {
    std::snprintf(name, sizeof(name), "var_%d", i);
    ASSERT_EQ(symtable_insert_var(table, name, types[i % type_count], false, &ret), ERR_OK);
  }

  ASSERT_EQ(symtable_insert_func(table, "my_main", TYPE_UNIT, true, &ret), ERR_OK);
  for (int i = 0; i < 9; i++) {
    std::snprintf(name, sizeof(name), "func_%d", i);
    ASSERT_EQ(symtable_insert_func(table, name, types[i % type_count], false, &ret), ERR_OK);
  }
  symtable_dump(table);
}