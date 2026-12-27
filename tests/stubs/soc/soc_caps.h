#pragma once
#define SOC_SPI_MAXIMUM_BUFFER_SIZE 64
#define SOC_SPI_PERIPH_CS_NUM(i) (((i)==0)? 2: (((i)==1)? 6: 3))
