#include "i2c.h"

//----- ST24C16 I2C configure -------


#define GET_I2C_SDA_PIN() 	( GPIO_ReadInputDataBit(I2C_PORT, I2C_SDA) )

#define I2C_DELAY_US 15

void SET_E2P_MODE(uint8_t bit)
{
  if( bit )
  {
    GPIO_SetBits(I2C_PORT, E2P_WC);
  }
  else
  {
    GPIO_ResetBits(I2C_PORT, E2P_WC);
  }
}
void SET_I2C_SCK_PIN(uint8_t bit)
{
  if( bit )
  {
    GPIO_SetBits(I2C_PORT, I2C_SCK);
  }
  else
  {
    GPIO_ResetBits(I2C_PORT, I2C_SCK);
  }
}

void SET_I2C_SDA_PIN(uint8_t bit)
{
  if( bit )
  {
    GPIO_SetBits(I2C_PORT, I2C_SDA);
  }
  else
  {
    GPIO_ResetBits(I2C_PORT, I2C_SDA);
  }
}

void SET_I2C_SDA_DIR(uint8_t out)
{
  GPIO_InitTypeDef GPIO_InitStructure;
  
  GPIO_InitStructure.GPIO_Pin =  I2C_SDA;
  if( out )
  {
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_OD;
  }
  else
  {
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
  }
  GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
  GPIO_Init(I2C_PORT, &GPIO_InitStructure);
}

#ifdef FX9A_ZEPHYR_I2C
volatile uint32_t fx9a_i2c_nack_count;
volatile uint8_t fx9a_i2c_last_nack_byte;
static uint8_t last_tx_byte;
/* Derived from Zephyr v4.2.0 drivers/i2c/i2c_bitbang.c
 * Copyright (c) 2017 Linaro Ltd.
 * SPDX-License-Identifier: Apache-2.0
 * Modified 2026-12-01 for FX-9A: split-byte legacy API, STM32 GPIO/DWT,
 * conservative standard-mode timing, bounded SCL wait and sticky errors.
 * See ../../third_party/zephyr/LICENSE.
 */
/* The legacy Mbed/StdPeriph CMSIS header does not expose DWT_Type
 * or the CYCCNT enable mask. Use the Cortex-M3 architectural registers
 * locally, without importing a conflicting second CMSIS core header.
 */
#define FX9A_DWT_CTRL (*(volatile uint32_t *)0xE0001000u)
#define FX9A_DWT_CYCCNT (*(volatile uint32_t *)0xE0001004u)
#define FX9A_DEMCR (*(volatile uint32_t *)0xE000EDFCu)
#define FX9A_DEMCR_TRCENA (1u << 24)
#define FX9A_DWT_CYCCNTENA (1u << 0)

static bool active, bus_fault, dwt_ready;
volatile uint32_t fx9a_i2c_bus_fault_count;

#endif
void i2c_init(void)
{
  GPIO_InitTypeDef GPIO_InitStructure;
  GPIO_SetBits(I2C_PORT, E2P_WC | I2C_SDA | I2C_SCK);
  
  GPIO_InitStructure.GPIO_Pin =  E2P_WC;
  GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
  GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
  GPIO_Init(I2C_PORT, &GPIO_InitStructure);
  
  GPIO_InitStructure.GPIO_Pin =  I2C_SDA | I2C_SCK;
  GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_OD;
  GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
  GPIO_Init(I2C_PORT, &GPIO_InitStructure);
  
  GPIO_SetBits(I2C_PORT, E2P_WC);
  
  /*I2C总线初始为高电平*/ 
  GPIO_SetBits(I2C_PORT, I2C_SDA);
  GPIO_SetBits(I2C_PORT, I2C_SCK);
#ifdef FX9A_ZEPHYR_I2C
  FX9A_DEMCR |= FX9A_DEMCR_TRCENA;
  FX9A_DWT_CTRL |= FX9A_DWT_CYCCNTENA;
  uint32_t before = FX9A_DWT_CYCCNT;
  for (unsigned i = 0; i < 16; ++i) __asm volatile ("nop");
  dwt_ready = FX9A_DWT_CYCCNT != before;
  active = bus_fault = false;
#endif
}


#ifdef FX9A_ZEPHYR_I2C
static void bb_delay(unsigned us)
{
  if (!dwt_ready) { delay_us(us); return; }
  uint32_t start = FX9A_DWT_CYCCNT;
  while ((uint32_t)(FX9A_DWT_CYCCNT - start) < us * 72u) {}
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
  SET_I2C_SCK_PIN(1);     // 发送总线时钟信号
  delay_us(I2C_DELAY_US); // 结束总线时间大于4us 
  
  SET_I2C_SDA_PIN(1);
  delay_us(I2C_DELAY_US); // 结束总线
}

void i2c_ack()
{
  SET_I2C_SDA_PIN(0);
  SET_I2C_SCK_PIN(1);
  delay_us(I2C_DELAY_US);
  
  SET_I2C_SCK_PIN(0);
  SET_I2C_SDA_PIN(1);
  delay_us(I2C_DELAY_US);
}

void i2c_noack()
{

  SET_I2C_SDA_PIN(1);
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
  SET_I2C_SCK_PIN(1);
  delay_us(I2C_DELAY_US);
  
  if( GET_I2C_SDA_PIN() )
    val = 1;
  SET_I2C_SCK_PIN(0);
  delay_us(I2C_DELAY_US);
  SET_I2C_SDA_DIR(OUTPUT);
  
  return ( (val==1)?NOACK:ACK );
}

void i2c_tx(uint8_t wdata)
{
  uint8_t i;

  for(i=0;i<8;i++)
  {
    if( (wdata & 0x80) == 0x80)
      SET_I2C_SDA_PIN(1);
    else
      SET_I2C_SDA_PIN(0);
    wdata <<= 1;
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
