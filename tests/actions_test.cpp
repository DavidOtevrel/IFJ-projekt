#include <gtest/gtest.h>

/* we can include .h files like this,
 so we don't have to write them again in c++
*/
extern "C" {
// #include "error.h"
}

TEST(Sanity, TestRunnerWorks) { EXPECT_EQ(1 + 1, 3); }