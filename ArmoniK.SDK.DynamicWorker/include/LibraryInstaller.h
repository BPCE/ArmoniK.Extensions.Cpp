#pragma once

#include "ZipArchive.h"
#include <cstddef>
#include <cstdint>
#include <string>

namespace ArmoniK {
namespace Sdk {
namespace DynamicWorker {

/**
 * @brief Parses the largest extracted size of a library archive, given in MiB
 * @param value_mib Value of the configuration key, a positive decimal integer. Empty means the default of ZipLimits
 * @return The size in bytes
 * @throws ArmoniKSdkException if the value is not a positive integer, or does not fit in 64 bits once in bytes
 */
std::uint64_t ParseMaxExtractedSize(const std::string &value_mib);

/**
 * @brief Writes the library blobs of a worker in a private directory, and removes that directory on destruction
 */
class LibraryInstaller {
public:
  /**
   * @brief Result of an installation
   */
  struct Installed {
    /**
     * @brief Path to the library file
     */
    std::string path;
    /**
     * @brief true if this call wrote or extracted the blob, false if it was already installed
     */
    bool installed;
  };

  /**
   * @brief Creates an installer. The private directory is created on first use
   * @param base_directory Directory where the private directory is created. Empty means $TMPDIR, else /tmp
   * @param limits Limits applied when extracting a zip archive
   */
  explicit LibraryInstaller(std::string base_directory, ZipLimits limits = ZipLimits());

  /**
   * @brief Removes the private directory, best effort
   * @note A library still loaded stays mapped after its file is removed
   */
  ~LibraryInstaller();

  LibraryInstaller(const LibraryInstaller &) = delete;
  LibraryInstaller &operator=(const LibraryInstaller &) = delete;

  /**
   * @brief Installs a library blob in the private directory, unless it is already there
   * @param blob_id Id of the library blob
   * @param library_path LibraryPath task option: path of the library inside the archive. Unused for a raw library
   * @param data Content of the blob
   * @param size Size of the content
   * @return Path to the library file, and whether this call installed it
   * @throws ArmoniKSdkException if the blob id or library_path is invalid, or the blob cannot be installed
   * @note A zip archive is extracted, as in the Java and C# SDKs, and the library at library_path inside it is
   *       returned. Any other content is taken as a raw shared library and written as is
   */
  Installed Install(const std::string &blob_id, const std::string &library_path, const char *data, std::size_t size);

  /**
   * @brief Private directory, empty until the first installation
   */
  const std::string &directory() const { return directory_; }

private:
  void CreateDirectory();
  Installed InstallArchive(const std::string &blob_id, const std::string &library_path, const char *data,
                           std::size_t size);
  Installed InstallRaw(const std::string &blob_id, const char *data, std::size_t size);

  std::string base_directory_;
  ZipLimits limits_;
  std::string directory_;
};

} // namespace DynamicWorker
} // namespace Sdk
} // namespace ArmoniK
