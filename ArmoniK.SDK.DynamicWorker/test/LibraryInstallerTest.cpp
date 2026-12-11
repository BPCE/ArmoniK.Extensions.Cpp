#include "LibraryInstaller.h"
#include "TestUtils.h"
#include <armonik/sdk/common/ArmoniKSdkException.h>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <vector>

using ArmoniK::Sdk::Common::ArmoniKSdkException;
using ArmoniK::Sdk::DynamicWorker::LibraryInstaller;
using ArmoniK::Sdk::DynamicWorker::ParseMaxExtractedSize;
using ArmoniK::Sdk::DynamicWorker::ZipLimits;
using TestUtils::BuildZip;
using TestUtils::ListDir;
using TestUtils::ReadFile;
using TestUtils::RemoveTree;
using TestUtils::TestEntry;

namespace {

bool Exists(const std::string &path) {
  struct stat st{};
  return ::lstat(path.c_str(), &st) == 0;
}

/**
 * @brief Installs into a fresh base directory, removed after each test
 */
class LibraryInstallerTest : public ::testing::Test {
protected:
  void SetUp() override {
    base = TestUtils::MakeTempDir("installer-test");
    installer.reset(new LibraryInstaller(base));
  }
  void TearDown() override {
    installer.reset();
    RemoveTree(base);
  }

  LibraryInstaller::Installed Install(const std::string &blob_id, const std::string &library_path,
                                      const std::string &data) {
    return installer->Install(blob_id, library_path, data.data(), data.size());
  }

  void ExpectRejected(const std::string &blob_id, const std::string &library_path, const std::string &data,
                      const std::string &message_part) {
    try {
      Install(blob_id, library_path, data);
      FAIL() << "accepted, expected an error containing '" << message_part << "'";
    } catch (const ArmoniKSdkException &e) {
      EXPECT_NE(std::string(e.what()).find(message_part), std::string::npos) << e.what();
    }
  }

  std::string base;
  std::unique_ptr<LibraryInstaller> installer;
};

} // namespace

TEST_F(LibraryInstallerTest, ExtractsAnArchiveOnceAndReusesIt) {
  const std::string zip = BuildZip({{"lib/libmain.so", "main"}, {"lib/libdep.so", "dep"}});
  const auto first = Install("blob", "lib/libmain.so", zip);
  EXPECT_TRUE(first.installed);
  EXPECT_EQ(ReadFile(first.path), "main");
  EXPECT_EQ(first.path.compare(0, installer->directory().size(), installer->directory()), 0) << first.path;

  // The same blob again, as for the next task using it: no extraction, same path
  const auto second = Install("blob", "lib/libmain.so", zip);
  EXPECT_FALSE(second.installed);
  EXPECT_EQ(second.path, first.path);

  // Another library of the same archive
  const auto dep = Install("blob", "./lib/libdep.so", zip);
  EXPECT_FALSE(dep.installed);
  EXPECT_EQ(ReadFile(dep.path), "dep");
}

TEST_F(LibraryInstallerTest, WritesARawLibraryOnceAndReusesIt) {
  const std::string elf = "\x7f"
                          "ELF raw library";
  const auto first = Install("raw", "", elf);
  EXPECT_TRUE(first.installed);
  EXPECT_EQ(ReadFile(first.path), elf);
  const auto second = Install("raw", "ignored", elf);
  EXPECT_FALSE(second.installed);
  EXPECT_EQ(second.path, first.path);
}

TEST_F(LibraryInstallerTest, LeavesNoTemporaryDirectoryWhenExtractionFails) {
  TestEntry entry{"lib.so", "content"};
  entry.corrupt_crc = true;
  ExpectRejected("blob", "lib.so", BuildZip({entry}), "CRC");
  EXPECT_TRUE(ListDir(installer->directory()).empty());

  // The blob can be installed later, from valid data
  EXPECT_TRUE(Install("blob", "lib.so", BuildZip({{"lib.so", "content"}})).installed);
}

TEST_F(LibraryInstallerTest, AppliesTheSizeLimit) {
  ZipLimits limits;
  limits.max_extracted_size = 10;
  installer.reset(new LibraryInstaller(base, limits));
  ExpectRejected("blob", "a.so", BuildZip({{"a.so", "123456"}, {"b.so", "123456"}}), "limit");
  EXPECT_TRUE(ListDir(installer->directory()).empty());
}

TEST_F(LibraryInstallerTest, RejectsInvalidLibraryPaths) {
  const std::string zip = BuildZip({{"lib/libmain.so", "main"}});
  ExpectRejected("blob", "", zip, "LibraryPath");
  ExpectRejected("blob", "/lib/libmain.so", zip, "absolute");
  ExpectRejected("blob", "../libmain.so", zip, "..");
  ExpectRejected("blob", "./", zip, "names no file");
  ExpectRejected("blob", "lib", zip, "not found");
  ExpectRejected("blob", "lib/missing.so", zip, "not found");
}

TEST_F(LibraryInstallerTest, ReportsAMissingLibraryInAnEmptyArchive) {
  ExpectRejected("blob", "lib.so", BuildZip({}), "not found in library archive");
}

TEST_F(LibraryInstallerTest, RejectsInvalidBlobIds) {
  const std::string zip = BuildZip({{"lib.so", "x"}});
  for (const std::string id : {"", ".", "..", "a/b", "../x"}) {
    ExpectRejected(id, "lib.so", zip, "Invalid library blob id");
  }
  // Nothing was created, not even the private directory
  EXPECT_TRUE(installer->directory().empty());
  EXPECT_TRUE(ListDir(base).empty());
}

TEST_F(LibraryInstallerTest, RemovesItsDirectoryOnDestruction) {
  Install("blob", "lib.so", BuildZip({{"lib.so", "x"}}));
  Install("raw", "", "raw library");
  const std::string directory = installer->directory();
  ASSERT_TRUE(Exists(directory));
  installer.reset();
  EXPECT_FALSE(Exists(directory));
  EXPECT_TRUE(ListDir(base).empty());
}

TEST(LibraryInstallerConfig, ParsesTheMaxExtractedSize) {
  EXPECT_EQ(ParseMaxExtractedSize(""), ZipLimits().max_extracted_size);
  EXPECT_EQ(ZipLimits().max_extracted_size, std::uint64_t(750) << 20);
  EXPECT_EQ(ParseMaxExtractedSize("1"), std::uint64_t(1) << 20);
  EXPECT_EQ(ParseMaxExtractedSize("8192"), std::uint64_t(8) << 30);
  // Largest value that fits in 64 bits once in bytes
  EXPECT_EQ(ParseMaxExtractedSize("17592186044415"), std::uint64_t(17592186044415) << 20);

  for (const std::string value : {"0", "-1", "1.5", "10 ", " 10", "1e3", "abc", "17592186044416"}) {
    EXPECT_THROW(ParseMaxExtractedSize(value), ArmoniKSdkException) << value;
  }
}
