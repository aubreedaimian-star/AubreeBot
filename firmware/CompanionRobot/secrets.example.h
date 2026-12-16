#pragma once
// Use a unique private 12-63 character Wi-Fi key. Empty disables the local hotspot.
#define ROBOT_AP_PASSWORD ""
// ============================================================================
//  Copy this file to secrets.h (same folder) and fill in your values.
//  secrets.h is listed in .gitignore - never commit it, never paste it in chat.
//  OpenAI keys do NOT belong here: they live only in backend/.env
// ============================================================================

#define WIFI_SSID       ""          // 2.4 GHz network
#define WIFI_PASSWORD   ""

// Optional second network (e.g. home). Leave empty if you only use one.
#define WIFI_SSID2      ""
#define WIFI_PASSWORD2  ""

// Web dashboard login. User name is fixed to "companion".
// Must be at least 8 characters, otherwise all control endpoints are disabled.
#define WEB_PASSWORD    ""

// Backend (FastAPI). Leave BACKEND_HOST empty to find it by UDP broadcast discovery.
#define BACKEND_HOST    ""
#define BACKEND_PORT    8000
#define DEVICE_TOKEN    ""          // must match DEVICE_TOKEN in backend/.env (optional)

// SwitchBot Bot. MAC as shown by "bot scan" (or the SwitchBot app), e.g. "C1:23:45:67:89:AB".
// Can also be saved at runtime with "bot save <mac>" - the saved value wins.
#define BOT_MAC         ""
// Only if you set a password on the Bot in the SwitchBot app (4 characters). Otherwise leave empty.
#define BOT_PASSWORD    ""

// Heater node (the second ESP32-S3 that presses the timer button with a servo).
// NODE_HOST: "heater-node.local" or its IP. NODE_TOKEN: must equal NODE_TOKEN in firmware/HeaterNode/secrets.h (min 12 chars).
// Leave NODE_HOST empty to keep using the SwitchBot BLE Bot instead.
#define NODE_HOST       ""
#define NODE_TOKEN      ""
