#include "ZipArchive.h"
#include "TestUtils.h"
#include <armonik/sdk/common/ArmoniKSdkException.h>
#include <gtest/gtest.h>
#include <string>
#include <sys/stat.h>
#include <vector>

using ArmoniK::Sdk::Common::ArmoniKSdkException;
using ArmoniK::Sdk::DynamicWorker::ExtractZipArchive;
using ArmoniK::Sdk::DynamicWorker::IsZipArchive;
using ArmoniK::Sdk::DynamicWorker::NormalizeArchivePath;
using ArmoniK::Sdk::DynamicWorker::ZipLimits;
using TestUtils::BuildZip;
using TestUtils::ReadFile;
using TestUtils::RemoveTree;
using TestUtils::TestEntry;

namespace {

/**
 * @brief Extracts into a fresh directory, removed after each test
 */
class ZipExtractTest : public ::testing::Test {
protected:
  void SetUp() override {
    root = TestUtils::MakeTempDir("zip-test");
    out = root + "/out";
    ASSERT_EQ(::mkdir(out.c_str(), 0700), 0);
  }
  void TearDown() override { RemoveTree(root); }

  void Extract(const std::string &archive, const ZipLimits &limits = ZipLimits()) {
    ExtractZipArchive(archive.data(), archive.size(), out, limits);
  }

  void ExpectRejected(const std::string &archive, const std::string &message_part) {
    try {
      Extract(archive);
      FAIL() << "archive accepted, expected an error containing '" << message_part << "'";
    } catch (const ArmoniKSdkException &e) {
      EXPECT_NE(std::string(e.what()).find(message_part), std::string::npos) << e.what();
    }
  }

  bool Exists(const std::string &relative) const {
    struct stat st{};
    return ::lstat((out + "/" + relative).c_str(), &st) == 0;
  }

  std::string root;
  std::string out;
};

} // namespace

TEST(ZipArchive, DetectsZipSignature) {
  const std::string zip = BuildZip({{"a", "x"}});
  EXPECT_TRUE(IsZipArchive(zip.data(), zip.size()));
  const std::string elf = "\x7f"
                          "ELF\x02\x01\x01";
  EXPECT_FALSE(IsZipArchive(elf.data(), elf.size()));
  EXPECT_FALSE(IsZipArchive("PK", 2));
  // An empty archive is only an end of central directory record
  const std::string empty = BuildZip({});
  EXPECT_TRUE(IsZipArchive(empty.data(), empty.size()));
}

TEST(ZipArchive, NormalizesRelativePaths) {
  EXPECT_EQ(NormalizeArchivePath("lib/libfoo.so"), "lib/libfoo.so");
  EXPECT_EQ(NormalizeArchivePath("./lib//libfoo.so"), "lib/libfoo.so");
  EXPECT_EQ(NormalizeArchivePath("lib\\libfoo.so"), "lib/libfoo.so");
  EXPECT_EQ(NormalizeArchivePath("dir/"), "dir");
}

TEST(ZipArchive, RejectsPathsOutsideTheArchive) {
  EXPECT_THROW(NormalizeArchivePath(""), ArmoniKSdkException);
  EXPECT_THROW(NormalizeArchivePath("/etc/passwd"), ArmoniKSdkException);
  EXPECT_THROW(NormalizeArchivePath("\\lib.so"), ArmoniKSdkException);
  EXPECT_THROW(NormalizeArchivePath("../lib.so"), ArmoniKSdkException);
  EXPECT_THROW(NormalizeArchivePath("lib/../../lib.so"), ArmoniKSdkException);
  EXPECT_THROW(NormalizeArchivePath("lib\\..\\lib.so"), ArmoniKSdkException);
}

TEST_F(ZipExtractTest, ExtractsStoredAndDeflatedFilesInSubdirectories) {
  const std::string big(200000, 'z'); // more than one inflate buffer
  TestEntry stored{"lib/libdep.so", "stored content"};
  stored.deflate = false;
  Extract(BuildZip({{"lib/", "", false, 040755}, stored, {"lib/plugins/libmain.so", big}, {"README", ""}}));

  EXPECT_EQ(ReadFile(out + "/lib/libdep.so"), "stored content");
  EXPECT_EQ(ReadFile(out + "/lib/plugins/libmain.so"), big);
  EXPECT_TRUE(Exists("README"));
  EXPECT_EQ(ReadFile(out + "/README"), "");
}

TEST_F(ZipExtractTest, AcceptsBackslashSeparators) {
  Extract(BuildZip({{"bin\\libfoo.so", "foo"}}));
  EXPECT_EQ(ReadFile(out + "/bin/libfoo.so"), "foo");
}

TEST_F(ZipExtractTest, RejectsPathTraversal) {
  ExpectRejected(BuildZip({{"../evil.so", "x"}}), "..");
  ExpectRejected(BuildZip({{"/tmp/evil.so", "x"}}), "absolute");
  EXPECT_FALSE(Exists("evil.so"));
}

TEST_F(ZipExtractTest, RejectsSymbolicLinks) {
  TestEntry link{"lib", "/etc"};
  link.deflate = false;
  link.unix_mode = 0120777;
  ExpectRejected(BuildZip({link, {"lib/passwd", "x"}}), "symbolic link");
}

TEST_F(ZipExtractTest, RejectsDuplicateEntries) {
  ExpectRejected(BuildZip({{"lib.so", "first"}, {"lib.so", "second"}}), "appears twice");
}

TEST_F(ZipExtractTest, RejectsCorruptCrc) {
  TestEntry entry{"lib.so", "content"};
  entry.corrupt_crc = true;
  ExpectRejected(BuildZip({entry}), "CRC");
}

TEST_F(ZipExtractTest, RejectsEntryLargerThanDeclared) {
  TestEntry entry{"lib.so", "content larger than declared"};
  entry.understate_size = true;
  ExpectRejected(BuildZip({entry}), "larger than declared");
}

TEST_F(ZipExtractTest, RejectsEncryptedEntries) {
  TestEntry entry{"lib.so", "content"};
  entry.flags = 1;
  ExpectRejected(BuildZip({entry}), "encrypted");
}

TEST_F(ZipExtractTest, RejectsZip64) { ExpectRejected(BuildZip({{"lib.so", "x"}}, 0xFFFF), "ZIP64"); }

TEST_F(ZipExtractTest, RejectsArchivesOverTheSizeLimit) {
  ZipLimits limits;
  limits.max_extracted_size = 10;
  const std::string zip = BuildZip({{"a.so", "123456"}, {"b.so", "123456"}});
  try {
    Extract(zip, limits);
    FAIL() << "archive accepted";
  } catch (const ArmoniKSdkException &e) {
    EXPECT_NE(std::string(e.what()).find("limit"), std::string::npos) << e.what();
  }
  // The limit is checked before anything is written
  EXPECT_FALSE(Exists("a.so"));
}

TEST_F(ZipExtractTest, RejectsTruncatedArchives) {
  const std::string zip = BuildZip({{"lib.so", std::string(1000, 'a')}});
  ExpectRejected(zip.substr(0, zip.size() / 2), "end of central directory");
  ExpectRejected("PK\x03\x04", "too small");
}
