#pragma once
#define SOC_SPI_MAXIMUM_BUFFER_SIZE 64
#define SOC_SPI_PERIPH_CS_NUM(i) (((i)==0)? 2: (((i)==1)? 6: 3))

#define SOC_UART_FIFO_LEN 128
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#define SOC_UART_HP_NUM 5
#else
#define SOC_UART_HP_NUM 3
#endif
