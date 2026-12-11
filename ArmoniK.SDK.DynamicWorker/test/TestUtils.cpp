#include "TestUtils.h"
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

namespace TestUtils {

namespace {

void Put16(std::string &out, std::uint16_t v) {
  out += static_cast<char>(v & 0xFF);
  out += static_cast<char>(v >> 8);
}

void Put32(std::string &out, std::uint32_t v) {
  Put16(out, static_cast<std::uint16_t>(v & 0xFFFF));
  Put16(out, static_cast<std::uint16_t>(v >> 16));
}

std::string RawDeflate(const std::string &content) {
  z_stream stream{};
  EXPECT_EQ(deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY), Z_OK);
  std::string out(deflateBound(&stream, content.size()), '\0');
  stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(content.data()));
  stream.avail_in = static_cast<uInt>(content.size());
  stream.next_out = reinterpret_cast<Bytef *>(&out[0]);
  stream.avail_out = static_cast<uInt>(out.size());
  EXPECT_EQ(deflate(&stream, Z_FINISH), Z_STREAM_END);
  out.resize(stream.total_out);
  deflateEnd(&stream);
  return out;
}

} // namespace

std::string BuildZip(const std::vector<TestEntry> &entries, std::uint16_t entry_count_override) {
  std::string archive;
  std::string directory;
  for (const auto &e : entries) {
    const std::string data = e.deflate ? RawDeflate(e.content) : e.content;
    std::uint32_t crc =
        crc32(0L, reinterpret_cast<const Bytef *>(e.content.data()), static_cast<uInt>(e.content.size()));
    if (e.corrupt_crc) {
      crc ^= 1;
    }
    const auto usize = static_cast<std::uint32_t>(e.content.size() - (e.understate_size ? 1 : 0));
    const auto csize = static_cast<std::uint32_t>(data.size());
    const auto method = static_cast<std::uint16_t>(e.deflate ? 8 : 0);
    const auto offset = static_cast<std::uint32_t>(archive.size());

    Put32(archive, 0x04034b50);
    Put16(archive, 20);
    Put16(archive, e.flags);
    Put16(archive, method);
    Put32(archive, 0); // time and date
    Put32(archive, crc);
    Put32(archive, csize);
    Put32(archive, usize);
    Put16(archive, static_cast<std::uint16_t>(e.name.size()));
    Put16(archive, 0);
    archive += e.name;
    archive += data;

    Put32(directory, 0x02014b50);
    Put16(directory, (3 << 8) | 20); // made by Unix
    Put16(directory, 20);
    Put16(directory, e.flags);
    Put16(directory, method);
    Put32(directory, 0);
    Put32(directory, crc);
    Put32(directory, csize);
    Put32(directory, usize);
    Put16(directory, static_cast<std::uint16_t>(e.name.size()));
    Put16(directory, 0);
    Put16(directory, 0);
    Put16(directory, 0);
    Put16(directory, 0);
    Put32(directory, e.unix_mode << 16);
    Put32(directory, offset);
    directory += e.name;
  }
  const auto directory_offset = static_cast<std::uint32_t>(archive.size());
  archive += directory;
  const auto count = entry_count_override ? entry_count_override : static_cast<std::uint16_t>(entries.size());
  Put32(archive, 0x06054b50);
  Put16(archive, 0);
  Put16(archive, 0);
  Put16(archive, count);
  Put16(archive, count);
  Put32(archive, static_cast<std::uint32_t>(directory.size()));
  Put32(archive, directory_offset);
  Put16(archive, 0);
  return archive;
}

std::string ReadFile(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

void RemoveTree(const std::string &path) {
  struct stat st{};
  if (::lstat(path.c_str(), &st) != 0) {
    return;
  }
  if (S_ISDIR(st.st_mode)) {
    if (DIR *dir = ::opendir(path.c_str())) {
      while (const dirent *entry = ::readdir(dir)) {
        const std::string name = entry->d_name;
        if (name != "." && name != "..") {
          RemoveTree(path + "/" + name);
        }
      }
      ::closedir(dir);
    }
    ::rmdir(path.c_str());
  } else {
    ::unlink(path.c_str());
  }
}

std::string MakeTempDir(const std::string &prefix) {
  const char *tmpdir = std::getenv("TMPDIR");
  const std::string tmpl = std::string(tmpdir && *tmpdir ? tmpdir : "/tmp") + "/" + prefix + "-XXXXXX";
  std::vector<char> name(tmpl.begin(), tmpl.end());
  name.push_back('\0');
  EXPECT_NE(::mkdtemp(name.data()), nullptr) << tmpl;
  return name.data();
}

std::vector<std::string> ListDir(const std::string &path) {
  std::vector<std::string> names;
  if (DIR *dir = ::opendir(path.c_str())) {
    while (const dirent *entry = ::readdir(dir)) {
      const std::string name = entry->d_name;
      if (name != "." && name != "..") {
        names.push_back(name);
      }
    }
    ::closedir(dir);
  }
  return names;
}

} // namespace TestUtils
