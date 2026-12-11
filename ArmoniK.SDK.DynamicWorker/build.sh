#!/usr/bin/env bash

script_path="$(dirname "${BASH_SOURCE:-$0}")"
source "${script_path}"/../tools/common.sh
working_dir="$(realpath "${script_path}/.." )"
dockerfile="${1:-"${working_dir}/ArmoniK.SDK.DynamicWorker/Dockerfile"}"
image_tag="${2:-"armonik-sdk-cpp-dynamicworker:${ARMONIK_SDK_VERSION_DEFAULT}"}"
api_version="${3:-"${ARMONIK_API_VERSION_DEFAULT}"}"
worker_version="${4:-"${ARMONIK_SDK_VERSION_DEFAULT}"}"
build_tests="${5:-OFF}"
docker build --rm  --no-cache -t "$image_tag" -f "$dockerfile" --build-arg="API_VERSION=${api_version}" --build-arg="WORKER_VERSION=${worker_version}" --build-arg="BUILD_TESTS=${build_tests}" "$working_dir"
