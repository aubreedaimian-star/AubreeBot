#pragma once
#include <cstdint>
typedef void* esp_timer_handle_t; typedef int esp_err_t;
#define ESP_OK 0
enum { ESP_TIMER_TASK = 0 };
struct esp_timer_create_args_t { void (*callback)(void*); void* arg; int dispatch_method; const char* name; bool skip_unhandled_events; };
inline esp_err_t esp_timer_create(const esp_timer_create_args_t*, esp_timer_handle_t* h){static int x; *h=&x; return ESP_OK;}
inline esp_err_t esp_timer_start_once(esp_timer_handle_t,uint64_t){return ESP_OK;} inline esp_err_t esp_timer_stop(esp_timer_handle_t){return ESP_OK;}
