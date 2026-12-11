#pragma once

#include "ApplicationManager.h"
#include "LibraryInstaller.h"
#include <armonik/common/logger/local_logger.h>
#include <armonik/sdk/common/Configuration.h>
#include <armonik/worker/Worker/ArmoniKWorker.h>
#include <string>

namespace ArmoniK {
namespace Sdk {
namespace DynamicWorker {
/**
 * @brief ArmoniK Worker that loads a dynamic library and executes method within it
 */
class DynamicWorker : public armonik::api::worker::ArmoniKWorker {
public:
  /**
   * @brief Creates a dynamic worker
   * @param agent Stub to communicate with the scheduling agent
   * @param config Configuration
   * @note Configuration key: `Worker__LibraryDirectory` (default: $TMPDIR, else /tmp) (type: string)
   * @note Directory where the library blobs are written, or extracted for a zip archive, before they are loaded, in a
   *       private subdirectory created by the worker. Set it to a writable volume when the root filesystem is
   *       read-only or has no /tmp. The worker removes its subdirectory when it stops.
   * @note Configuration key: `Worker__MaxLibraryExtractionSizeMB` (default: 750) (type: integer)
   * @note Largest total size, in MiB, of the files extracted from a library blob uploaded as a zip archive. A larger
   *       archive fails the task before anything is written. Each archive stays extracted until the worker stops, so
   *       keep it below the ephemeral storage of the pod. Checked at startup: a value that is not a positive integer
   *       stops the worker.
   * @note Configuration key: `Worker__PreloadLibraryPath` (default: empty, no preloading) (type: string)
   * @note Path of a convention-mode library to load at startup, before the first task, together with its service
   *       (armonik_create_service). A task using the same library path, service namespace and service name then
   *       reuses them; the path is compared as given. A task uploading its library as a blob never matches, so the
   *       first such task unloads the preloaded library. If preloading fails, a warning is logged and the first task
   *       loads the library as without preloading.
   * @note Configuration key: `Worker__PreloadServiceNamespace` (default: empty) (type: string)
   * @note Service namespace passed to armonik_create_service when preloading. Must match the application_namespace
   *       of the tasks, or the first task creates the service again.
   * @note Configuration key: `Worker__PreloadServiceName` (default: empty) (type: string)
   * @note Service name passed to armonik_create_service when preloading. Must match the application_service of the
   *       tasks, or the first task creates the service again.
   */
  explicit DynamicWorker(std::unique_ptr<armonik::api::grpc::v1::agent::Agent::Stub> agent,
                         const ArmoniK::Sdk::Common::Configuration &config,
                         const armonik::api::common::logger::Logger &logger);

  /**
   * @brief Executes the task given by the task handler
   * @param taskHandler Task handler
   * @return Whether the task executed successfully or not
   */
  armonik::api::worker::ProcessStatus Execute(armonik::api::worker::TaskHandler &taskHandler) override;

private:
  /**
   * @brief Loads the library given by Worker__PreloadLibraryPath and creates its service, if that key is set
   * @param config Configuration
   * @note A failure is logged as a warning, not thrown
   */
  void PreloadLibrary(const ArmoniK::Sdk::Common::Configuration &config);

  /**
   * @brief Local logger
   */
  armonik::api::common::logger::LocalLogger logger;

  /**
   * @brief Application manager
   */
  ArmoniK::Sdk::DynamicWorker::ApplicationManager manager;

  /**
   * @brief Installs the library blobs in a private directory, removed when the worker is destroyed
   */
  LibraryInstaller installer_;
};
} // namespace DynamicWorker
} // namespace Sdk
} // namespace ArmoniK
