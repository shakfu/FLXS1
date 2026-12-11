// Host stand-in: the driver headers only need these names to compile.
#pragma once
#include <stdint.h>
struct HostSpiRegs
{
  volatile uint32_t SR, POPR, PUSHR, MCR, CTAR0, CTAR1, RSER;
};
extern HostSpiRegs KINETISK_SPI0;
#define SPI0_MCR (KINETISK_SPI0.MCR)
#define SPI0_SR (KINETISK_SPI0.SR)
#define SPI0_PUSHR (KINETISK_SPI0.PUSHR)
#define SPI0_POPR (KINETISK_SPI0.POPR)
#define SPI_SR_EOQF 0x10000000
#define SPI_SR_TCF 0x80000000
#define SPI_MCR_MSTR 0x80000000
#define SPI_MCR_CLR_RXF 0x00000400
#define SPI_MCR_CLR_TXF 0x00000800
#define SPI_PUSHR_CONT 0x80000000
#define SPI_PUSHR_EOQ 0x08000000
#define SPI_PUSHR_CTAS(n) (((n) & 7) << 28)
#define SPI_PUSHR_PCS(n) (((n) & 31) << 16)
class SPIClass
{
public:
  void begin() {}
  uint8_t transfer(uint8_t) { return 0; }
  void setMOSI(uint8_t) {}
  void setMISO(uint8_t) {}
  void setSCK(uint8_t) {}
};
extern SPIClass SPI;
