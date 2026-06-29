#pragma once

#include <stdint.h>

#include <memory>
#include <string>

#include "common/common_service.h"

namespace spdlog {
class logger;
}

namespace anchor {

struct AnchorData {
  std::string title;
  std::string data;
  uint32_t priority;
};

class AnchorReportImpl;
class AnchorReport {
 public:
  AnchorReport(std::shared_ptr<spdlog::logger> logger,
               CommonService common_service, std::string work_path);

  ~AnchorReport();

  void Start();

  void InsertData(const AnchorData& data);

 private:
  std::unique_ptr<AnchorReportImpl> impl_;
};

}  // namespace anchor
