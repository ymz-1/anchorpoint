#include <chrono>
#include <iostream>
#include <thread>

#include "src/context/context.h"
#include "src/report/anchor_report.h"

int main() {
  anchor::Context::GetGlobalContext().Start();

  anchor::CommonService common_service;
  common_service.app_name = "test_app";
  common_service.app_version = "1.0.0";
  common_service.host = "localhost";
  common_service.topic = "test_topic";
  common_service.port = "5678";
  anchor::AnchorReport anchor_report(nullptr, common_service, "D:/");
  anchor_report.Start();

  std::thread t1([&]() {
    for (int i = 0; i < 100; ++i) {
      anchor::AnchorData data;
      data.title = "test_title";
      data.data = "test_data";
      data.priority = i;
      anchor_report.InsertData(data);
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
  });

  std::thread t2([&]() {
    for (int i = 0; i < 100; ++i) {
      anchor::AnchorData data;
      data.title = "test_2title";
      data.data = "test_2data";
      data.priority = i;
      anchor_report.InsertData(data);
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
  });
  t1.join();
  t2.join();
  std::this_thread::sleep_for(std::chrono::hours(1));
  return 0;
}
