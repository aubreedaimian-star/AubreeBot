#pragma once
#include "FreeRTOS.h"
inline StreamBufferHandle_t xStreamBufferCreate(size_t,size_t){static int x; return &x;}
inline size_t xStreamBufferSend(StreamBufferHandle_t,const void*,size_t n,TickType_t){return n;}
inline size_t xStreamBufferReceive(StreamBufferHandle_t,void*,size_t,TickType_t){return 0;}
inline size_t xStreamBufferBytesAvailable(StreamBufferHandle_t){return 0;} inline BaseType_t xStreamBufferIsEmpty(StreamBufferHandle_t){return pdTRUE;}
inline BaseType_t xStreamBufferReset(StreamBufferHandle_t){return pdTRUE;}
