#pragma once
#include "FreeRTOS.h"
inline QueueHandle_t xQueueCreate(int,size_t){static int x; return &x;}
inline BaseType_t xQueueSend(QueueHandle_t,const void*,TickType_t){return pdTRUE;} inline BaseType_t xQueueReceive(QueueHandle_t,void*,TickType_t){return pdFALSE;}
inline UBaseType_t uxQueueMessagesWaiting(QueueHandle_t){return 0;}
