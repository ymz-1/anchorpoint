#include "report/anchor_report.h"

#include <chrono>
#include <filesystem>

#include "boost/asio/deadline_timer.hpp"
#include "boost/asio/io_service.hpp"
#include "context/context.h"
#include "crypt/crypt.h"
#include "database/database.h"
#include "report/http_report.h"
#include "spdlog/sinks/stdout_color_sinks.h"
#include "spdlog/spdlog.h"

namespace anchor {

static const char kDbName[] = "anchor.db";

class AnchorReportImpl {
 public:
  AnchorReportImpl(std::shared_ptr<spdlog::logger> logger,
                   CommonService common_service, std::string work_path)
      : logger_(std::move(logger)),
        common_service_(std::move(common_service)),
        work_dir_(std::move(work_path)) {
    if (logger_ == nullptr) {
      logger_ = spdlog::stdout_color_mt("anchor");
    }
    std::string key = AESCrypt::GetKey("anchor_salt", "anchor_password");
    crypt_ = std::make_unique<AESCrypt>(key);
    SPDLOG_LOGGER_INFO(logger_, "AnchorReportImpl init success");
    Context::GetGlobalContext().GetReportStrand().post([this]() { Init_(); });
  }

  ~AnchorReportImpl() = default;

  void Start();

  void InsertData(const AnchorData& data);

 private:
  void Init_();

  void ReportCache_();

  void NextCycle_();

  AnchorDb::Data MakeDbData_(const AnchorData& data);

  std::string GenReportData_(const std::vector<AnchorDb::Data>& datas);

  bool ReportData_(const std::string& data);

 private:
  std::shared_ptr<spdlog::logger> logger_;
  std::string work_dir_;
  std::unique_ptr<AnchorDb> db_;
  CommonService common_service_;
  std::unique_ptr<anchor::Crypt> crypt_;

  std::unique_ptr<boost::asio::deadline_timer> timer_;

  std::vector<AnchorDb::Data> data_caches_;
};

void AnchorReportImpl::Init_() {
  std::filesystem::path db_path = work_dir_;
  SPDLOG_LOGGER_INFO(logger_, "AnchorReportImpl init db path: {}",
                     db_path.string());
  db_path /= kDbName;
  db_ = std::make_unique<AnchorDb>(db_path.string());
}

void AnchorReportImpl::Start() {
  SPDLOG_LOGGER_INFO(logger_, "AnchorReportImpl start");

  timer_ = std::make_unique<boost::asio::deadline_timer>(
      Context::GetGlobalContext().GetMainContext(),
      boost::posix_time::seconds(5));

  timer_->async_wait(Context::GetGlobalContext().GetReportStrand().wrap(
      [this](const boost::system::error_code& ec) {
        if (ec) {
          logger_->error("AnchorReportImpl::Start error: {}", ec.message());
          return;
        }
        ReportCache_();
      }));
}

void AnchorReportImpl::InsertData(const AnchorData& data) {
  Context::GetGlobalContext().GetReportStrand().post(
      [this, data]() { db_->InsertData(MakeDbData_(data)); });
}

bool AnchorReportImpl::ReportData_(const std::string& data) {
  HttpReporter reporter(logger_);
  return reporter.Host(common_service_.host)
      .Topic(common_service_.topic)
      .Port(common_service_.port)
      .Body(data)
      .Report();
}

void AnchorReportImpl::ReportCache_() {
  SPDLOG_LOGGER_INFO(logger_, "AnchorReportImpl report cache");
  if (data_caches_.empty()) {
    data_caches_ = db_->QueryData(10);
  }

  if (!data_caches_.empty()) {
    std::string report_data = GenReportData_(data_caches_);
    if (ReportData_(report_data)) {
      db_->DeleteDatas(data_caches_);
      data_caches_.clear();
    }
  }

  NextCycle_();
}

std::string AnchorReportImpl::GenReportData_(
    const std::vector<AnchorDb::Data>& datas) {
  nlohmann::json json_datas;
  for (const auto& data : datas) {
    std::string content =
        crypt_->Decrypt(data.content.data(), data.content.size());
    SPDLOG_LOGGER_INFO(logger_, "AnchorReportImpl report data content size: {}",
                       data.content.size());
    json_datas.push_back(content);
  }
  std::string ret = json_datas.dump();
  return ret;
}

AnchorDb::Data AnchorReportImpl::MakeDbData_(const AnchorData& data) {
  AnchorDb::Data db_data;
  db_data.id = -1;
  db_data.priority = data.priority;
  db_data.timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::system_clock::now().time_since_epoch())
                          .count();
  nlohmann::json json_data;
  json_data["title"] = data.title;
  json_data["data"] = data.data;
  json_data["user_id"] = common_service_.user_id;
  json_data["app_version"] = common_service_.app_version;
  json_data["app_name"] = common_service_.app_name;
  json_data["custom_data"] = common_service_.custom_data;
  json_data["system_version"] = common_service_.system_version;
  json_data["device_name"] = common_service_.device_name;
  json_data["device_id"] = common_service_.device_id;
  json_data["anchor_version"] = common_service_.anchor_version;
  json_data["lifecycle_id"] = common_service_.lifecycle_id;
  json_data["priority"] = data.priority;
  json_data["timestamp"] = CommonService::GetNowDate();
  json_data["process_time"] = CommonService::GetProcessTime();
  json_data["report_id"] = CommonService::GetRandomId();
  std::string report_data = crypt_->Encrypt(json_data.dump());
  db_data.content = std::vector<char>(report_data.begin(), report_data.end());
  SPDLOG_LOGGER_INFO(logger_, "AnchorReportImpl insert data size: {}",
                     db_data.content.size());

  return db_data;
}

void AnchorReportImpl::NextCycle_() {
  SPDLOG_LOGGER_INFO(logger_, "AnchorReportImpl next cycle");
  timer_->expires_at(timer_->expires_at() + boost::posix_time::seconds(5));
  timer_->async_wait([this](const boost::system::error_code& ec) {
    if (ec) {
      logger_->error("AnchorReportImpl::NextCycle_ error: {}", ec.message());
      return;
    }
    Context::GetGlobalContext().GetReportStrand().post(
        [this]() { ReportCache_(); });
  });
}

// ========

AnchorReport::AnchorReport(std::shared_ptr<spdlog::logger> logger,
                           CommonService common_service, std::string work_path)
    : impl_(std::make_unique<AnchorReportImpl>(
          std::move(logger), std::move(common_service), std::move(work_path))) {
}

void AnchorReport::Start() { impl_->Start(); }

void AnchorReport::InsertData(const AnchorData& data) {
  impl_->InsertData(data);
}

AnchorReport::~AnchorReport() {}

}  // namespace anchor
