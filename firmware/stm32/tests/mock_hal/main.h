#ifndef SX_TEST_MOCK_MAIN_H
#define SX_TEST_MOCK_MAIN_H
#include <stdint.h>
typedef enum { HAL_OK = 0, HAL_ERROR = 1, HAL_BUSY = 2, HAL_TIMEOUT = 3 } HAL_StatusTypeDef;
typedef struct { void *Instance; } I2C_HandleTypeDef;
typedef struct { void *Instance; } UART_HandleTypeDef;
uint32_t HAL_GetTick(void);
#endif
