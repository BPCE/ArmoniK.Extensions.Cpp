#include "ApplicationManager.h"
#include <armonik/sdk/common/ArmoniKSdkException.h>
#include <armonik/sdk/common/Configuration.h>
#include <armonik/sdk/common/TaskPayload.h>
#include <armonik/sdk/common/internal/ConventionPayload.h>
#include <climits>
#include <cstdlib>
#include <sstream>

namespace ArmoniK {
namespace Sdk {
namespace DynamicWorker {

ApplicationManager &ApplicationManager::UseApplication(const AppId &appId) & {
  if (appId == currentId) {
    return *this;
  }
  service_manager.clear();
  currentLibraryPath.clear();
  std::string filename(applicationsBasePath + '/' + appId.application_name +
                       (appId.application_version.empty() ? "" : "." + appId.application_version));
  currentLibrary = DynamicLib(filename.c_str());

  functionPointers = ArmoniKFunctionPointers{currentLibrary.get<armonik_create_service_t>("armonik_create_service"),
                                             currentLibrary.get<armonik_destroy_service_t>("armonik_destroy_service"),
                                             currentLibrary.get<armonik_enter_session_t>("armonik_enter_session"),
                                             currentLibrary.get<armonik_leave_session_t>("armonik_leave_session"),
                                             currentLibrary.get<armonik_call_t>("armonik_call")};
  currentId = appId;
  logger.info("Successfully loaded application " + appId.application_name + " ( " + appId.application_version + " )");
  return *this;
}
ApplicationManager &ApplicationManager::UseService(const ServiceId &serviceId) & {
  if (!service_manager.matches(serviceId)) {
    service_manager = ServiceManager(functionPointers, serviceId);
  }

  return *this;
}
ApplicationManager &ApplicationManager::UseSession(const std::string &sessionId) & {
  service_manager.UseSession(sessionId);
  return *this;
}
armonik::api::worker::ProcessStatus ApplicationManager::Execute(armonik::api::worker::TaskHandler &taskHandler,
                                                                const std::string &method_name,
                                                                const std::string &method_arguments) {
  return service_manager.Execute(taskHandler, method_name, method_arguments);
}

armonik::api::worker::ProcessStatus ApplicationManager::Execute(armonik::api::worker::TaskHandler &taskHandler,
                                                                const std::string &method_name,
                                                                const std::map<std::string, std::string> &inputs,
                                                                const std::map<std::string, std::string> &outputs) {
  ArmoniK::Sdk::Common::ConventionPayload payload;
  payload.inputs = inputs;
  payload.outputs = outputs;
  return Execute(taskHandler, method_name, payload.Serialize());
}

ApplicationManager &ApplicationManager::UseLibrary(const ArmoniK::Sdk::Common::DynamicLibrary &lib,
                                                   const std::string &service_namespace,
                                                   const std::string &service_name) & {
  // Resolve paths that contain a '/', so that two spellings of the same file ("./", "..", symlink) reuse the library
  // already loaded, for example the one preloaded at startup. A bare name is kept as is: dlopen searches it in the
  // library search path, not in the current directory. A path that cannot be resolved is also kept as is, so that
  // dlopen reports the error.
  std::string library_path = lib.library_path;
  if (library_path.find('/') != std::string::npos) {
    char resolved[PATH_MAX];
    if (::realpath(library_path.c_str(), resolved) != nullptr) {
      library_path = resolved;
    }
  }

  if (library_path == currentLibraryPath && service_name == currentLibraryServiceName) {
    return *this;
  }
  service_manager.clear();
  currentId.clear();
  // Forget the current library until the new one is fully set up, so that a failure below never leaves a stale cache
  // entry that a later call would reuse with no service
  currentLibraryPath.clear();
  currentLibraryServiceName.clear();
  currentLibrary = DynamicLib(library_path.c_str());

  const std::string prefix = "armonik";
  functionPointers =
      ArmoniKFunctionPointers{currentLibrary.get<armonik_create_service_t>((prefix + "_create_service").c_str()),
                              currentLibrary.get<armonik_destroy_service_t>((prefix + "_destroy_service").c_str()),
                              currentLibrary.get<armonik_enter_session_t>((prefix + "_enter_session").c_str()),
                              currentLibrary.get<armonik_leave_session_t>((prefix + "_leave_session").c_str()),
                              currentLibrary.get<armonik_call_t>((prefix + "_call").c_str())};

  service_manager = ServiceManager(functionPointers, ServiceId({library_path, ""}, service_namespace, service_name));
  currentLibraryPath = library_path;
  currentLibraryServiceName = service_name;
  logger.info("Successfully loaded library " + library_path);
  return *this;
}
ApplicationManager::~ApplicationManager() {
  // The service must be destroyed while its library is still loaded. Members are destroyed in reverse order of
  // declaration, which would unload currentLibrary before destroying service_manager.
  service_manager.clear();
}
ApplicationManager::ApplicationManager(const ArmoniK::Sdk::Common::Configuration &config,
                                       const armonik::api::common::logger::Logger &logger)
    : functionPointers(), logger(logger.local()) {
  applicationsBasePath = config.get("Worker__ApplicationBasePath");
  if (applicationsBasePath.empty()) {
    applicationsBasePath = "/data";
  }
}
} // namespace DynamicWorker
} // namespace Sdk
} // namespace ArmoniK
