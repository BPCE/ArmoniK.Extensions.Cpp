#pragma once

#include <string>

namespace ArmoniK {
namespace Sdk {
namespace Common {

/**
 * @brief Helper structure holding information to perform dynamic lib loading
 */
struct DynamicLibrary {
  // Keys used in TaskOptions.options
  static constexpr const char *KeyConventionVersion = "ConventionVersion";
  static constexpr const char *KeyLibraryPath = "LibraryPath";
  static constexpr const char *KeySymbol = "Symbol";
  // Blob ID of an uploaded library: a zip archive, or a raw .so. When set, the worker
  // downloads the library from ArmoniK blob storage at task execution time instead of reading it from
  // the local filesystem. With an archive, LibraryPath is the path of the library inside it.
  static constexpr const char *KeyLibraryBlobId = "LibraryBlobId";
  static constexpr const char *ConventionVersion = "v1";

  // Path to the .so to load: inside the zip archive when library_blob_id is set, as in the Java and
  // C# SDKs, else on the worker filesystem. Unused with a raw .so blob.
  std::string library_path;

  /* Name of the method to call in the library (passed as function_name to armonik_call).
   * Required in convention mode when the payload does not carry a method name. */
  std::string symbol;

  // Blob ID of an uploaded library: a zip archive, or a raw .so. When non-empty the
  // worker fetches the blob from the task's data dependencies, extracts the archive or writes the .so
  // to a private directory, then dlopens the library. Set via SessionService::UploadLibrary(path, lib).
  std::string library_blob_id;
};

} // namespace Common
} // namespace Sdk
} // namespace ArmoniK
