#pragma once

#include <string>

namespace ArmoniK {
namespace Sdk {
namespace DynamicWorker {

/**
 * @brief Resolves the LibraryPath of a library on the worker filesystem against the library root
 * @param root Library root, from Worker__LibraryRoot. Empty means no root
 * @param library_path LibraryPath task option
 * @return library_path unchanged if root is empty, else the path of library_path under root
 * @throws ArmoniKSdkException if root is set and library_path is empty, absolute, or contains a ".." component
 * @note The check is on the path only: a symbolic link under the root is followed, wherever it points
 */
std::string ResolveLibraryPath(const std::string &root, const std::string &library_path);

} // namespace DynamicWorker
} // namespace Sdk
} // namespace ArmoniK
