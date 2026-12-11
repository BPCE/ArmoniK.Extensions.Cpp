#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace ArmoniK {
namespace Sdk {
namespace DynamicWorker {

/**
 * @brief Limits applied when extracting a zip archive, against archives that expand without bound
 */
struct ZipLimits {
  /**
   * @brief Largest total size of the extracted files, in bytes. The default, 750 MiB, is the one of the Java worker
   */
  std::uint64_t max_extracted_size = std::uint64_t(750) << 20;
};

/**
 * @brief Tells whether a buffer holds a zip archive, from its leading signature
 * @param data Buffer
 * @param size Size of the buffer
 * @return true if the buffer starts with the signature of a zip local file header, or of an end of central directory
 *         record (an empty archive)
 */
bool IsZipArchive(const char *data, std::size_t size);

/**
 * @brief Normalizes a relative path inside an archive
 * @param path Path, with '/' or '\' as separator
 * @return The path with '/' separators, without empty or "." components
 * @throws ArmoniKSdkException if the path is empty, absolute, or contains a ".." component
 */
std::string NormalizeArchivePath(const std::string &path);

/**
 * @brief Extracts a zip archive into a directory
 * @param data Archive content
 * @param size Size of the archive
 * @param directory Existing directory, empty, where the entries are written. Files are created with mode 0600 and
 *        directories with mode 0700
 * @param limits Limits checked before anything is written
 * @throws ArmoniKSdkException if the archive is malformed, uses an unsupported feature (ZIP64, encryption, a
 *         compression method other than stored or deflate, several disks), has an entry that is a symbolic link,
 *         escapes the directory or appears twice, fails its CRC check, or exceeds the limits; or if a file cannot be
 *         written. On error, the directory may hold part of the archive: the caller removes it
 */
void ExtractZipArchive(const char *data, std::size_t size, const std::string &directory,
                       const ZipLimits &limits = ZipLimits());

} // namespace DynamicWorker
} // namespace Sdk
} // namespace ArmoniK
