#pragma once

#include <stdint.h>

#define ANCHOR_EXPORT __declspec(dllexport)

extern "C" {

typedef struct Anchor Anchor;

struct AnchorConfig {
  const char* host;
  const char* port;
  const char* topic;
  const char* user_id;
  const char* app_version;
  const char* app_name;
  const char* custom_data;
};

ANCHOR_EXPORT Anchor* Anchor_Create(const char* work_dir);

ANCHOR_EXPORT void Anchor_Destroy(Anchor* anchor);

ANCHOR_EXPORT int32_t Anchor_Start(Anchor* anchor, AnchorConfig* config);

ANCHOR_EXPORT int32_t Anchor_Report(Anchor* anchor, const char* title,
                                    const char* data, uint32_t priority);
}
