#include <chrono>
#include <thread>

#include "include/anchor.h"

int main() {
  Anchor* anchor = Anchor_Create("D:/anchor");
  if (!anchor) {
    return -1;
  }
  AnchorConfig config;
  config.host = "localhost";
  config.port = "5678";
  config.topic = "test_topic";
  config.user_id = "test_user";
  config.app_version = "1.0.0";
  config.app_name = "test_app";
  config.custom_data = "{\"test\":\"test\"}";
  Anchor_Start(anchor, &config);

  std::thread t1([&]() {
    for (int i = 0; i < 100; ++i) {
      Anchor_Report(anchor, "test_title", "test_data", i);
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
  });

  std::thread t2([&]() {
    for (int i = 0; i < 100; ++i) {
      Anchor_Report(anchor, "test_2title", "test_2data", i);
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
  });

  t1.join();
  t2.join();
  std::this_thread::sleep_for(std::chrono::hours(1));
  Anchor_Destroy(anchor);
  return 0;
}
