#include "anchor_core.h"

#include "common/common_service.h"
#include "context/context.h"
#include "report/anchor_report.h"
#include "spdlog/sinks/basic_file_sink.h"
#include "spdlog/sinks/stdout_color_sinks.h"
#include "spdlog/spdlog.h"
#include "third_party/nlohmann/json.hpp"

void Anchor::InitWorkPath_(const std::string& work_dir) {
  std::filesystem::path _work_dir(work_dir);
  if (!std::filesystem::exists(_work_dir)) {
    std::filesystem::create_directories(_work_dir);
  }

  work_path_ = _work_dir / "anchor";
  if (!std::filesystem::exists(work_path_)) {
    std::filesystem::create_directories(work_path_);
  }
}

void Anchor::InitLogger_() {
  auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();

  std::filesystem::path _log_dir = work_path_ / "anchor.log";
  auto file_sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(
      _log_dir.string(), true);

  logger_ = std::shared_ptr<spdlog::logger>(
      new spdlog::logger("anchor_sink", {console_sink, file_sink}));

  // ref: https://github.com/gabime/spdlog/wiki/3.-Custom-formatting
  logger_->set_pattern("[%c] [%s:%#] [%l] %v");
  logger_->set_level(spdlog::level::trace);
}

std::shared_ptr<spdlog::logger> Anchor::Logger() { return logger_; }

Anchor::Anchor(const std::string& work_dir) {
  anchor::Context::GetGlobalContext().Start();
  InitWorkPath_(work_dir);
  InitLogger_();

  SPDLOG_LOGGER_INFO(Logger(), "Anchor init success");
}

Anchor::~Anchor() {}

AnchorResult Anchor::Start(const Config& config) {
  anchor::CommonService common_service;
  common_service.host = config.host;
  common_service.port = config.port;
  common_service.topic = config.topic;
  common_service.user_id = config.user_id;
  common_service.app_version = config.app_version;
  common_service.app_name = config.app_name;
  common_service.custom_data = nlohmann::json::parse(config.custom_data);

  anchor_report_ = std::make_unique<anchor::AnchorReport>(
      logger_, std::move(common_service), work_path_.string());
  anchor_report_->Start();
  return AnchorResult::kAnchorOk;
}

AnchorResult Anchor::Report(std::string title, std::string data,
                            uint32_t priority) {
  anchor::AnchorData anchor_data;
  anchor_data.title = std::move(title);
  anchor_data.data = std::move(data);
  anchor_data.priority = priority;
  anchor_report_->InsertData(anchor_data);
  return AnchorResult::kAnchorOk;
}
