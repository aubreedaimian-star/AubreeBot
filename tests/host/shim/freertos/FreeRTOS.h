#pragma once
#include <cstdint>
#include <cstddef>
typedef void* TaskHandle_t; typedef void* SemaphoreHandle_t; typedef void* QueueHandle_t; typedef void* StreamBufferHandle_t;
typedef int BaseType_t; typedef uint32_t TickType_t; typedef unsigned UBaseType_t;
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define portMAX_DELAY 0xffffffffu
#define pdMS_TO_TICKS(x) (x)
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
inline void portENTER_CRITICAL(portMUX_TYPE*){} inline void portEXIT_CRITICAL(portMUX_TYPE*){}
inline void vTaskDelay(TickType_t){}
inline BaseType_t xTaskCreatePinnedToCore(void(*)(void*),const char*,uint32_t,void*,UBaseType_t,TaskHandle_t*,int){return pdPASS;}
inline uint32_t ulTaskNotifyTake(BaseType_t,TickType_t){return 0;} inline void xTaskNotifyGive(TaskHandle_t){}
