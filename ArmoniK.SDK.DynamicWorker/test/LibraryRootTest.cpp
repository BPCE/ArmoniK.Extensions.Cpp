#include "LibraryRoot.h"
#include <armonik/sdk/common/ArmoniKSdkException.h>
#include <gtest/gtest.h>

using ArmoniK::Sdk::Common::ArmoniKSdkException;
using ArmoniK::Sdk::DynamicWorker::ResolveLibraryPath;

TEST(LibraryRoot, NoRootKeepsThePath) {
  EXPECT_EQ(ResolveLibraryPath("", "/opt/libs/libfoo.so"), "/opt/libs/libfoo.so");
  EXPECT_EQ(ResolveLibraryPath("", "libfoo.so"), "libfoo.so");
  EXPECT_EQ(ResolveLibraryPath("", "../libfoo.so"), "../libfoo.so");
}

TEST(LibraryRoot, ResolvesUnderTheRoot) {
  EXPECT_EQ(ResolveLibraryPath("/opt/libs", "libfoo.so"), "/opt/libs/libfoo.so");
  EXPECT_EQ(ResolveLibraryPath("/opt/libs/", "libfoo.so"), "/opt/libs/libfoo.so");
  EXPECT_EQ(ResolveLibraryPath("/opt/libs", "pricing/libfoo.so"), "/opt/libs/pricing/libfoo.so");
}

TEST(LibraryRoot, SpellingsOfOnePathResolveTheSame) {
  EXPECT_EQ(ResolveLibraryPath("/opt/libs", "./pricing//libfoo.so"), "/opt/libs/pricing/libfoo.so");
}

TEST(LibraryRoot, RefusesPathsOutsideTheRoot) {
  EXPECT_THROW(ResolveLibraryPath("/opt/libs", ""), ArmoniKSdkException);
  EXPECT_THROW(ResolveLibraryPath("/opt/libs", "/etc/libfoo.so"), ArmoniKSdkException);
  EXPECT_THROW(ResolveLibraryPath("/opt/libs", "../libfoo.so"), ArmoniKSdkException);
  EXPECT_THROW(ResolveLibraryPath("/opt/libs", "pricing/../../libfoo.so"), ArmoniKSdkException);
}
