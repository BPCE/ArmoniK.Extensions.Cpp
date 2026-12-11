#include "DynamicWorker.h"
#include "ApplicationManager.h"
#include "LibraryRoot.h"
#include <armonik/sdk/common/ArmoniKSdkException.h>
#include <armonik/sdk/common/ConventionTask.h>
#include <armonik/sdk/common/Diagnostics.h>
#include <armonik/sdk/common/DynamicLibrary.h>
#include <armonik/sdk/common/TaskOptions.h>
#include <armonik/sdk/common/TaskPayload.h>
#include <exception>

namespace ArmoniK {
namespace Sdk {
namespace DynamicWorker {

namespace {
ZipLimits LibraryArchiveLimits(const ArmoniK::Sdk::Common::Configuration &config) {
  ZipLimits limits;
  limits.max_extracted_size = ParseMaxExtractedSize(config.get("Worker__MaxLibraryExtractionSizeMB"));
  return limits;
}
} // namespace

DynamicWorker::DynamicWorker(std::unique_ptr<armonik::api::grpc::v1::agent::Agent::Stub> agent,
                             const ArmoniK::Sdk::Common::Configuration &config,
                             const armonik::api::common::logger::Logger &logger)
    : ArmoniKWorker(std::move(agent)), logger(logger.local({{"WorkerName", "DynamicWorker"}})), manager(config, logger),
      installer_(config.get("Worker__LibraryDirectory"), LibraryArchiveLimits(config)),
      library_root_(config.get("Worker__LibraryRoot")) {
  PreloadLibrary(config);
}

void DynamicWorker::PreloadLibrary(const ArmoniK::Sdk::Common::Configuration &config) {
  ArmoniK::Sdk::Common::DynamicLibrary lib;
  lib.library_path = config.get("Worker__PreloadLibraryPath");
  if (lib.library_path.empty()) {
    return;
  }
  const std::string service_namespace = config.get("Worker__PreloadServiceNamespace");
  const std::string service_name = config.get("Worker__PreloadServiceName");

  logger.info("Preloading library " + lib.library_path + " (service namespace '" + service_namespace +
              "', service name '" + service_name + "')");
  try {
    // Resolved as a task's LibraryPath, so that a task naming the same library matches the preloaded one
    lib.library_path = ResolveLibraryPath(library_root_, lib.library_path);
    manager.UseLibrary(lib, service_namespace, service_name);
  } catch (const std::exception &e) {
    logger.warning("Failed to preload library " + lib.library_path +
                   ", it will be loaded by the first task: " + e.what());
  } catch (...) {
    logger.warning("Failed to preload library " + lib.library_path +
                   ", it will be loaded by the first task: unknown error");
  }
}

armonik::api::worker::ProcessStatus DynamicWorker::Execute(armonik::api::worker::TaskHandler &taskHandler) {
  try {
    const auto &rawOptions = taskHandler.getTaskOptions();

    // Convention path: ConventionVersion key present in task options
    const ArmoniK::Sdk::Common::TaskOptions opts(rawOptions);
    if (ArmoniK::Sdk::Common::ConventionTask::IsConventionTask(opts)) {
      const auto &deps = taskHandler.getDataDependencies();
      const auto task = ArmoniK::Sdk::Common::ConventionTask::Decode(opts, taskHandler.getPayload(), deps);
      auto lib = opts.GetDynamicLibrary();

      // Blob-based loading: the client uploads the library as a blob, which ArmoniK downloads before the worker runs.
      // A zip archive is extracted and the library at LibraryPath inside it is loaded, as in the Java and C# SDKs. A
      // raw shared library is loaded as is.
      if (!lib.library_blob_id.empty()) {
        const auto blob_it = deps.find(lib.library_blob_id);
        if (blob_it == deps.end()) {
          throw ArmoniK::Sdk::Common::ArmoniKSdkException("Library blob '" + lib.library_blob_id +
                                                          "' not found in data dependencies");
        }
        const auto installed =
            installer_.Install(lib.library_blob_id, lib.library_path, blob_it->second.data(), blob_it->second.size());
        if (installed.installed) {
          logger.info("Installed library blob " + lib.library_blob_id + " to " + installed.path);
        }
        lib.library_path = installed.path;
      } else {
        // Library on the worker filesystem: LibraryPath is relative to Worker__LibraryRoot when that key is set
        lib.library_path = ResolveLibraryPath(library_root_, lib.library_path);
      }

      return manager.UseLibrary(lib, rawOptions.application_namespace(), rawOptions.application_service())
          .UseSession(taskHandler.getSessionId())
          .Execute(taskHandler, task.method_name, task.inputs, task.outputs);
    }

    // Legacy path: use application_name / application_version based loading
    ARMONIK_SDK_SUPPRESS_DEPRECATED_BEGIN
    auto legacyPayload = ArmoniK::Sdk::Common::TaskPayload::Deserialize(taskHandler.getPayload());
    ARMONIK_SDK_SUPPRESS_DEPRECATED_END
    AppId appId{rawOptions.application_name(), rawOptions.application_version()};
    ServiceId serviceId(appId, rawOptions.application_namespace(), rawOptions.application_service());
    return manager.UseApplication(appId)
        .UseService(serviceId)
        .UseSession(taskHandler.getSessionId())
        .Execute(taskHandler, legacyPayload.method_name, legacyPayload.arguments);
  } catch (const ArmoniK::Sdk::Common::ArmoniKSdkException &e) {
    return armonik::api::worker::ProcessStatus(e.what());
  }
}

} // namespace DynamicWorker
} // namespace Sdk
} // namespace ArmoniK
