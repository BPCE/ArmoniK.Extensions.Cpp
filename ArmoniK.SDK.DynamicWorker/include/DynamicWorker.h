#pragma once

#include "ApplicationManager.h"
#include <armonik/common/logger/local_logger.h>
#include <armonik/sdk/common/Configuration.h>
#include <armonik/worker/Worker/ArmoniKWorker.h>
#include <cstddef>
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
   * @note Directory where the library blobs are written before they are loaded, in a private subdirectory created by
   *       the worker. Set it to a writable volume when the root filesystem is read-only or has no /tmp.
   * @note Configuration key: `Worker__PreloadLibraryPath` (default: empty, no preloading) (type: string)
   * @note Path of a convention-mode library to load at startup, before the first task, together with its service
   *       (armonik_create_service). A task using the same library and service name then reuses it instead of loading
   *       it. If preloading fails (library not found, missing symbol, armonik_create_service throws), a warning is
   *       logged, the library is unloaded, and the first task loads it again. A crash or a hang in the library's
   *       static initializers or in armonik_create_service cannot be caught, and now happens at startup. A task using
   *       another library, or a library blob, replaces the preloaded one. The file is read once at startup: replacing
   *       it at the same path afterwards has no effect until the worker restarts or loads another library.
   * @note Configuration key: `Worker__PreloadServiceNamespace` (default: empty) (type: string)
   * @note Service namespace passed to armonik_create_service when preloading. Should match the application_namespace
   *       of the tasks.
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

  /**
   * @brief Removes the libraries written by this worker
   */
  ~DynamicWorker();

private:
  /**
   * @brief Loads the library given by Worker__PreloadLibraryPath and creates its service, if that key is set
   * @param config Configuration
   * @note A failure to load the library or to create its service is logged as a warning, not thrown, and the
   *       library is then loaded by the first task
   */
  void PreloadLibrary(const ArmoniK::Sdk::Common::Configuration &config);

  /**
   * @brief Writes a library blob to this worker's private directory, unless it is already there
   * @param blob_id Id of the library blob
   * @param data Content of the library
   * @param size Size of the content
   * @return Path to the library file
   */
  std::string InstallLibrary(const std::string &blob_id, const char *data, std::size_t size);

  /**
   * @brief Private directory where the library blobs are written, created on first use
   */
  std::string library_dir_;

  /**
   * @brief Local logger
   */
  armonik::api::common::logger::LocalLogger logger;

  /**
   * @brief Application manager
   */
  ArmoniK::Sdk::DynamicWorker::ApplicationManager manager;

  /**
   * @brief Directory where library_dir_ is created, from Worker__LibraryDirectory. Empty means $TMPDIR, else /tmp
   */
  std::string library_base_dir_;
};
} // namespace DynamicWorker
} // namespace Sdk
} // namespace ArmoniK
