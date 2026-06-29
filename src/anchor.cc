#include "include/anchor.h"

#include <iostream>

#include "anchor_core.h"

extern "C" {

Anchor* Anchor_Create(const char* work_dir) {
  if (!work_dir) {
    return nullptr;
  }
  return new Anchor(work_dir);
}

void Anchor_Destroy(Anchor* anchor) {
  if (anchor) {
    delete anchor;
  }
}

int32_t Anchor_Start(Anchor* anchor, AnchorConfig* config) {
  if (!anchor || !config) {
    return AnchorResult::kAnchorInvalidParam;
  }
  Anchor::Config anchor_config;
  if (config->host) {
    anchor_config.host = config->host;
  }
  if (config->port) {
    anchor_config.port = config->port;
  }
  if (config->topic) {
    anchor_config.topic = config->topic;
  }
  if (config->user_id) {
    anchor_config.user_id = config->user_id;
  }
  if (config->app_version) {
    anchor_config.app_version = config->app_version;
  }
  if (config->app_name) {
    anchor_config.app_name = config->app_name;
  }
  if (config->custom_data) {
    anchor_config.custom_data = config->custom_data;
  }
  return anchor->Start(anchor_config);
}

int32_t Anchor_Report(Anchor* anchor, const char* title, const char* data,
                      uint32_t priority) {
  if (!anchor || !title || !data) {
    return AnchorResult::kAnchorInvalidParam;
  }
  return anchor->Report(title, data, priority);
}
}
