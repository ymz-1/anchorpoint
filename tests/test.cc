#include "gtest/gtest.h"
#include "include/anchor.h"

TEST(AnchorBasicTest, Test1) { Anchor_Create("D:/project/AnchorPoint"); }

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
