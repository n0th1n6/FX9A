#include "i2c.h"

//----- ST24C16 I2C configure -------


#define GET_I2C_SDA_PIN() 	( ((I2C_PORT->IDR & (I2C_SDA)) != 0u) )

#define I2C_DELAY_US 15
/* Direct register writes have none of StdPeriph's GPIO call overhead.
 * Give SDA time to settle while SCL is low before every data/ACK clock.
 * Keep this explicit rather than depending on compiler instruction timing.
 */
#define I2C_SETUP_US 5

/* Runtime evidence for debugger diagnosis; no change to bus timing constants. */
volatile uint32_t fx9a_i2c_nack_count;
volatile uint8_t fx9a_i2c_last_nack_byte;
static uint8_t last_tx_byte;

void SET_E2P_MODE(uint8_t bit)
{
  if( bit )
  {
    (I2C_PORT->BSRR = (E2P_WC));
  }
  else
  {
    (I2C_PORT->BRR = (E2P_WC));
  }
}
void SET_I2C_SCK_PIN(uint8_t bit)
{
  if( bit )
  {
    (I2C_PORT->BSRR = (I2C_SCK));
  }
  else
  {
    (I2C_PORT->BRR = (I2C_SCK));
  }
}

void SET_I2C_SDA_PIN(uint8_t bit)
{
  if( bit )
  {
    (I2C_PORT->BSRR = (I2C_SDA));
  }
  else
  {
    (I2C_PORT->BRR = (I2C_SDA));
  }
}

/* Match StdPeriph GPIO_Mode_Out_OD / GPIO_Mode_IN_FLOATING exactly.
 * STM32F1 CRL: each pin has CNF[1:0]:MODE[1:0] (four bits).
 * PE4 output open-drain at 2 MHz = 0x6; floating input = 0x4.
 * Only PE4's nibble is changed, leaving other GPIOE pins untouched.
 */
void SET_I2C_SDA_DIR(uint8_t out)
{
  const uint32_t shift = 4u * 4u; /* PE4 in GPIOE->CRL */
  const uint32_t mode = out ? 0x6u : 0x4u;
  I2C_PORT->CRL = (I2C_PORT->CRL & ~(0xfu << shift)) |
                  (mode << shift);
}

#ifdef FX9A_ZEPHYR_I2C
/* Derived from Zephyr v4.2.0 drivers/i2c/i2c_bitbang.c
 * Copyright (c) 2017 Linaro Ltd.
 * SPDX-License-Identifier: Apache-2.0
 * Modified 2026-12-01 for FX-9A: split-byte legacy API, STM32 GPIO/DWT,
 * conservative standard-mode timing, bounded SCL wait and sticky errors.
 * See ../third_party/zephyr/LICENSE.
 */
static bool active, bus_fault, dwt_ready;
volatile uint32_t fx9a_i2c_bus_fault_count;

#endif
void i2c_init(void)
{
  /* Release both I2C lines and assert write protect before enabling
   * outputs. board_init() has already enabled the GPIOE clock.
   * The 24LC16 is not written by this initialization routine.
   */
  I2C_PORT->BSRR = E2P_WC | I2C_SDA | I2C_SCK;

  /* Exact STM32F1 CRL equivalents of the working StdPeriph setup:
   * PE2: GPIO_Mode_Out_PP, 2 MHz  -> 0x2
   * PE3: GPIO_Mode_Out_OD, 2 MHz  -> 0x6
   * PE4: GPIO_Mode_Out_OD, 2 MHz  -> 0x6
   */
  const uint32_t mask = (0xfu << 8) | (0xfu << 12) | (0xfu << 16);
  const uint32_t config = (0x2u << 8) | (0x6u << 12) | (0x6u << 16);
  I2C_PORT->CRL = (I2C_PORT->CRL & ~mask) | config;
#ifdef FX9A_ZEPHYR_I2C
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  uint32_t before = DWT->CYCCNT;
  for (unsigned i = 0; i < 16; ++i) __NOP();
  dwt_ready = DWT->CYCCNT != before;
  active = bus_fault = false;
#endif
}


#ifdef FX9A_ZEPHYR_I2C
static void bb_delay(unsigned us)
{
  if (!dwt_ready) { delay_us(us); return; }
  uint32_t start = DWT->CYCCNT;
  while ((uint32_t)(DWT->CYCCNT - start) < us * 72u) {}
}
static bool bb_sda(void) { return (I2C_PORT->IDR & I2C_SDA) != 0u; }
static void bb_scl(bool high)
{
  SET_I2C_SCK_PIN(high);
  if (!high) return;
  for (unsigned i = 0; i < 100; ++i) {
    if (I2C_PORT->IDR & I2C_SCK) return;
    bb_delay(1);
  }
  if (!bus_fault) ++fx9a_i2c_bus_fault_count;
  bus_fault = true;
}
/* Open drain remains configured throughout; a high output releases SDA. */
static void bb_write_bit(bool bit)
{
  SET_I2C_SDA_PIN(bit);
  bb_delay(1);
  bb_scl(true);
  bb_delay(5);
  bb_scl(false);
  bb_delay(5);
}
static bool bb_read_bit(void)
{
  SET_I2C_SDA_PIN(1);
  bb_delay(1);
  bb_scl(true);
  bb_delay(5);
  bool bit = bb_sda();
  bb_scl(false);
  bb_delay(5);
  return bit;
}
bool i2c_bus_ok(void) { return !bus_fault; }
void i2c_start(void)
{
  if (!active) bus_fault = false;
  SET_I2C_SDA_PIN(1);
  bb_delay(5);
  bb_scl(true);
  bb_delay(5);
  if (!bb_sda()) {
    if (!bus_fault) ++fx9a_i2c_bus_fault_count;
    bus_fault = true;
  }
  SET_I2C_SDA_PIN(0);
  bb_delay(5);
  bb_scl(false);
  bb_delay(5);
  active = true;
}
void i2c_stop(void)
{
  bb_scl(false);
  SET_I2C_SDA_PIN(0);
  bb_delay(5);
  bb_scl(true);
  bb_delay(5);
  SET_I2C_SDA_PIN(1);
  bb_delay(5);
  if (!bb_sda()) {
    if (!bus_fault) ++fx9a_i2c_bus_fault_count;
    bus_fault = true;
  }
  active = false;
}
void i2c_reset(void)
{
  /* Recover with write protection asserted, then release WP. */
  SET_E2P_MODE(1);
  bus_fault = false;
  active = false;
  SET_I2C_SDA_PIN(1);
  for (unsigned i = 0; i < 9; ++i) {
    bb_scl(false); bb_delay(5);
    bb_scl(true); bb_delay(5);
  }
  i2c_stop();
  SET_E2P_MODE(0);
}
void i2c_ack(void) { bb_write_bit(false); SET_I2C_SDA_PIN(1); }
void i2c_noack(void) { bb_write_bit(true); }
uint8_t i2c_getack(void)
{
  bool nack = bb_read_bit() || bus_fault;
  if (nack) {
    fx9a_i2c_last_nack_byte = last_tx_byte;
    ++fx9a_i2c_nack_count;
  }
  return nack ? NOACK : ACK;
}
void i2c_tx(uint8_t byte)
{
  last_tx_byte = byte;
  uint8_t mask = 0x80;
  do { bb_write_bit((byte & mask) != 0); } while (mask >>= 1);
  SET_I2C_SDA_PIN(1);
}
uint8_t i2c_rx(void)
{
  unsigned byte = 1u;
  do { byte = (byte << 1) | bb_read_bit(); } while (!(byte & 0x100u));
  return (uint8_t)byte;
}

#else
void i2c_reset()
{
  SET_E2P_MODE(0);
  SET_I2C_SDA_PIN(1);
  SET_I2C_SCK_PIN(0);
  delay_us(I2C_DELAY_US); // 钳住总线准备发数据
  
  for(uint8_t i=0; i<9; i++)
  {
    SET_I2C_SCK_PIN(1);
    delay_us(I2C_DELAY_US); // 钳住总线准备发数据
    SET_I2C_SCK_PIN(0);
    delay_us(I2C_DELAY_US); // 钳住总线准备发数据
  }
}

void i2c_start()
{
  SET_I2C_SCK_PIN(1);
  SET_I2C_SDA_PIN(1);
  delay_us(I2C_DELAY_US); // 起始条件建立时间大于4.7us 
  
  SET_I2C_SDA_PIN(0);
  delay_us(I2C_DELAY_US); // 起始条件锁定时间大于4us 
  
  SET_I2C_SCK_PIN(0);
  delay_us(I2C_DELAY_US); // 钳住总线准备发数据
}

void i2c_stop()
{
  SET_I2C_SDA_PIN(0);
  delay_us(I2C_SETUP_US);
  SET_I2C_SCK_PIN(1);     // 发送总线时钟信号
  delay_us(I2C_DELAY_US); // 结束总线时间大于4us 
  
  SET_I2C_SDA_PIN(1);
  delay_us(I2C_DELAY_US); // 结束总线
}

void i2c_ack()
{
  SET_I2C_SDA_PIN(0);
  delay_us(I2C_SETUP_US);
  SET_I2C_SCK_PIN(1);
  delay_us(I2C_DELAY_US);
  
  SET_I2C_SCK_PIN(0);
  SET_I2C_SDA_PIN(1);
  delay_us(I2C_DELAY_US);
}

void i2c_noack()
{

  SET_I2C_SDA_PIN(1);
  delay_us(I2C_SETUP_US);
  SET_I2C_SCK_PIN(1);
  delay_us(I2C_DELAY_US);
  
  SET_I2C_SCK_PIN(0);
  SET_I2C_SDA_PIN(0);
  delay_us(I2C_DELAY_US);
}

uint8_t i2c_getack()
{
  uint8_t val = 0;
  
  /* 为输入做准备，确保从机ACK真正为低 */
  SET_I2C_SDA_PIN(1);
  SET_I2C_SDA_DIR(INPUT);
  delay_us(I2C_SETUP_US);
  SET_I2C_SCK_PIN(1);
  delay_us(I2C_DELAY_US);
  
  if( GET_I2C_SDA_PIN() )
    val = 1;
  SET_I2C_SCK_PIN(0);
  delay_us(I2C_DELAY_US);
  SET_I2C_SDA_DIR(OUTPUT);
  
  if (val) {
    fx9a_i2c_last_nack_byte = last_tx_byte;
    ++fx9a_i2c_nack_count;
  }
  return ( (val==1)?NOACK:ACK );
}

void i2c_tx(uint8_t wdata)
{
  uint8_t i;
  last_tx_byte = wdata;

  for(i=0;i<8;i++)
  {
    if( (wdata & 0x80) == 0x80)
      SET_I2C_SDA_PIN(1);
    else
      SET_I2C_SDA_PIN(0);
    wdata <<= 1;
    delay_us(I2C_SETUP_US);
    SET_I2C_SCK_PIN(1);
    delay_us(I2C_DELAY_US);	//Confirm the time of csk high level over 4.7us
    SET_I2C_SCK_PIN(0);
    delay_us(I2C_DELAY_US);  
  }
  SET_I2C_SDA_PIN(1);
}

uint8_t i2c_rx()
{
  uint8_t i;
  uint8_t tmp = 0;
  

  SET_I2C_SDA_PIN(1);	//Release data bus
  SET_I2C_SDA_DIR(INPUT);
  delay_us(I2C_SETUP_US);
  for(i=0;i<8;i++)
  {
    
    SET_I2C_SCK_PIN(1);
    delay_us(I2C_DELAY_US);
    tmp <<= 1;
    if( GET_I2C_SDA_PIN() )
      tmp |= 0x01;
    SET_I2C_SCK_PIN(0);
    delay_us(I2C_DELAY_US);
  }
  SET_I2C_SDA_DIR(OUTPUT);
  return tmp;
}


#endif
