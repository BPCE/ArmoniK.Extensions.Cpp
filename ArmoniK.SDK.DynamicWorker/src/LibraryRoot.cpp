#include "LibraryRoot.h"
#include "ZipArchive.h"
#include <armonik/sdk/common/ArmoniKSdkException.h>

namespace ArmoniK {
namespace Sdk {
namespace DynamicWorker {

std::string ResolveLibraryPath(const std::string &root, const std::string &library_path) {
  if (root.empty()) {
    return library_path;
  }
  std::string relative;
  try {
    relative = NormalizeArchivePath(library_path);
  } catch (const ArmoniK::Sdk::Common::ArmoniKSdkException &e) {
    throw ArmoniK::Sdk::Common::ArmoniKSdkException("Invalid library path '" + library_path +
                                                    "': Worker__LibraryRoot is set, so a path relative to '" + root +
                                                    "' without '..' is expected (" + e.what() + ")");
  }
  return root.back() == '/' ? root + relative : root + '/' + relative;
}

} // namespace DynamicWorker
} // namespace Sdk
} // namespace ArmoniK
