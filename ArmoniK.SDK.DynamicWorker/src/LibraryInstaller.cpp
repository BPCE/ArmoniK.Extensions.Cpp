#include "LibraryInstaller.h"
#include <armonik/sdk/common/ArmoniKSdkException.h>
#include <armonik/sdk/common/DynamicLibrary.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <limits>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace ArmoniK {
namespace Sdk {
namespace DynamicWorker {

using ArmoniK::Sdk::Common::ArmoniKSdkException;
using ArmoniK::Sdk::Common::DynamicLibrary;

namespace {
/**
 * @brief Removes a file or a directory tree, best effort. Symbolic links are removed, not followed
 */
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

/**
 * @brief Creates a directory with mode 0700 from a template ending in XXXXXX
 * @return The path of the directory
 */
std::string MakeTempDirectory(const std::string &tmpl, const std::string &hint = "") {
  std::vector<char> name(tmpl.begin(), tmpl.end());
  name.push_back('\0');
  if (::mkdtemp(name.data()) == nullptr) {
    throw ArmoniKSdkException("Failed to create directory " + tmpl + ": " + std::strerror(errno) + hint);
  }
  return name.data();
}
} // namespace

std::uint64_t ParseMaxExtractedSize(const std::string &value_mib) {
  if (value_mib.empty()) {
    return ZipLimits().max_extracted_size;
  }
  constexpr std::uint64_t kMiB = std::uint64_t(1) << 20;
  std::uint64_t mib = 0;
  for (const char c : value_mib) {
    if (c < '0' || c > '9' || mib > (std::numeric_limits<std::uint64_t>::max() / kMiB - (c - '0')) / 10) {
      mib = 0;
      break;
    }
    mib = mib * 10 + static_cast<std::uint64_t>(c - '0');
  }
  if (mib == 0) {
    throw ArmoniKSdkException("Invalid Worker__MaxLibraryExtractionSizeMB '" + value_mib +
                              "': a positive whole number of MiB is expected");
  }
  return mib * kMiB;
}

LibraryInstaller::LibraryInstaller(std::string base_directory, ZipLimits limits)
    : base_directory_(std::move(base_directory)), limits_(limits) {}

LibraryInstaller::~LibraryInstaller() {
  if (!directory_.empty()) {
    RemoveTree(directory_);
  }
}

LibraryInstaller::Installed LibraryInstaller::Install(const std::string &blob_id, const std::string &library_path,
                                                      const char *data, std::size_t size) {
  if (blob_id.empty() || blob_id == "." || blob_id == ".." || blob_id.find('/') != std::string::npos) {
    throw ArmoniKSdkException("Invalid library blob id '" + blob_id + "'");
  }

  CreateDirectory();
  if (IsZipArchive(data, size)) {
    return InstallArchive(blob_id, library_path, data, size);
  }
  return InstallRaw(blob_id, data, size);
}

void LibraryInstaller::CreateDirectory() {
  // Private directory of this worker process. mkdtemp replaces the trailing XXXXXX with random characters and creates
  // the directory with mode 0700, so no other user can guess its name, create it first, or write in it.
  if (directory_.empty()) {
    std::string base = base_directory_;
    if (base.empty()) {
      const char *tmpdir = std::getenv("TMPDIR");
      base = tmpdir && *tmpdir ? tmpdir : "/tmp";
    }
    directory_ =
        MakeTempDirectory(base + "/armonik-libs-XXXXXX", ". Set Worker__LibraryDirectory to a writable directory");
  }
}

LibraryInstaller::Installed LibraryInstaller::InstallArchive(const std::string &blob_id,
                                                             const std::string &library_path, const char *data,
                                                             std::size_t size) {
  const std::string key = DynamicLibrary::KeyLibraryPath;
  if (library_path.empty()) {
    throw ArmoniKSdkException("Library blob '" + blob_id + "' is a zip archive: set the '" + key +
                              "' task option to the path of the library inside it");
  }
  std::string relative;
  try {
    relative = NormalizeArchivePath(library_path);
  } catch (const ArmoniKSdkException &e) {
    throw ArmoniKSdkException("Invalid '" + key + "' task option for library archive '" + blob_id + "': " + e.what());
  }
  if (relative.empty()) {
    throw ArmoniKSdkException("Invalid '" + key + "' task option for library archive '" + blob_id + "': '" +
                              library_path + "' names no file");
  }

  // The data of a result never changes, so an archive already extracted is reused. Extracting it again would also
  // change the files under a library that may still be loaded.
  const std::string archive_directory = directory_ + "/lib-" + blob_id;
  bool installed = false;
  if (::access(archive_directory.c_str(), F_OK) != 0) {
    // Extract to a temporary directory, then rename it, so the archive directory is either absent or complete
    const std::string tmp_directory = MakeTempDirectory(archive_directory + ".tmp-XXXXXX");
    try {
      ExtractZipArchive(data, size, tmp_directory, limits_);
    } catch (...) {
      RemoveTree(tmp_directory);
      throw;
    }
    if (::rename(tmp_directory.c_str(), archive_directory.c_str()) != 0) {
      const std::string error = std::strerror(errno);
      RemoveTree(tmp_directory);
      throw ArmoniKSdkException("Failed to install library archive to " + archive_directory + ": " + error);
    }
    installed = true;
  }

  const std::string path = archive_directory + "/" + relative;
  struct stat st{};
  if (::stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
    throw ArmoniKSdkException("Library '" + library_path + "' not found in library archive '" + blob_id + "'");
  }
  return {path, installed};
}

LibraryInstaller::Installed LibraryInstaller::InstallRaw(const std::string &blob_id, const char *data,
                                                         std::size_t size) {
  // The data of a result never changes, so a library already written is reused. Rewriting it would also change the
  // file under a library that may still be loaded.
  const std::string path = directory_ + "/lib-" + blob_id + ".so";
  if (::access(path.c_str(), F_OK) == 0) {
    return {path, false};
  }

  // Write to a temporary file, then rename it, so the library file is either absent or complete
  const std::string tmp_path = path + ".tmp";
  {
    std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
    out.write(data, static_cast<std::streamsize>(size));
    out.close();
    if (!out) {
      ::unlink(tmp_path.c_str());
      throw ArmoniKSdkException("Failed to write library to " + tmp_path);
    }
  }
  if (::rename(tmp_path.c_str(), path.c_str()) != 0) {
    const std::string error = std::strerror(errno);
    ::unlink(tmp_path.c_str());
    throw ArmoniKSdkException("Failed to install library to " + path + ": " + error);
  }
  return {path, true};
}

} // namespace DynamicWorker
} // namespace Sdk
} // namespace ArmoniK
