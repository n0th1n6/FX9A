/*
  本软件 没有设置和读取 滤波器状态的命令 (N和W)
*/

#include "bsp_kenwood.h"
#include "splash_screen.h"
#include "bsp_usart.h"
#include "bsp_oled_api.h"
#include "bsp_iambic_keyer.h"
#include "bsp_key.h"
#include "cat_validation.h"
#include "bsp_frequency.h"
#include "tuning_policy.h"

/**
 * itoa() 将整型值转换为字符串
 * itoa() 将长整型值转换为字符串
 * ultoa() 将无符号长整型值转换为字符串 
*/
uint32_t StringToDec(uint8_t *pBuf, uint8_t len)
{
  uint32_t result = 0;
  for (uint8_t i = 0; i < len; ++i) {
    if (pBuf[i] < '0' || pBuf[i] > '9' ||
        result > (UINT32_MAX - (pBuf[i] - '0')) / 10u) return UINT32_MAX;
    result = result * 10u + (pBuf[i] - '0');
  }
  return result;
}

void DecToString(uint8_t *pBuf, uint8_t len, int32_t dat)
{
  int32_t sign;  
  
  if( (sign=dat) < 0)
  {
    dat = -dat;
  }
  
  for(uint8_t i=0; i<len; i++)
  {
    pBuf[len-1-i] = dat % 10 + '0'; 
    dat /= 10;
  }
   
  if(sign < 0) 
    pBuf[0] = '-'; 
}
//整数转字符串,整数(最大长度 10 位) + (符号位 1 位 [-]) + (字符串结束'\0' [1位])
void Myitoa(int32_t n, uint8_t str[]) 
{ 
    int32_t i, sign; 
    uint8_t s[12]; 
    uint8_t j=0;
    
    if((sign=n) < 0) 
        n=-n; 
    i=0; 
    do 
    { 
        s[i++] = n % 10 + '0'; 
    }while ((n/=10) > 0); 

    if(sign < 0) 
        s[i++] = '-'; 

    s[i] = '\0'; 

    //for (; i>0; i-- )
    do{
        str[j++] = s[i-1];
    }while(--i > 0);
}


void Kenwood_BaudSet(uint8_t baud)
{
  if (baud >= SIZE_OF_BAUD || RF_IsTx() || (FREQ.item & MEMItem) || AIMgr.item)
  {
    return;
  }
  if (FREQ.item & VFOItem) VFO_Save();
  FREQ.numOfbaud = baud;
  if (FREQ.item & VFOBItem) VFO.CurrBaudOfVfoB = baud;
  else VFO.CurrBaudOfVfoA = baud;
  VFO_Get();
  DRMgr.item |= FREQItem | RADIOItem | FILItem;
}

void Kenwood_BuildTransceiverStatus()
{
  uint8_t buf[40];
  uint8_t len = 0;
  
  buf[len ++] = 'I';
  buf[len ++] = 'F';
  
  // P1 显示频率
  buf[len ++] = '0';
  buf[len ++] = '0';
  buf[len ++] = '0';
  DecToString(&buf[len], 7, (int32_t)FREQ.val);
  len += 7;
  buf[len ++] = '0';
  
  // P2 Spaces(5)
  buf[len ++] = ' ';
  buf[len ++] = ' ';
  buf[len ++] = ' ';
  buf[len ++] = ' ';
  buf[len ++] = ' ';
  
  // P3 RIT/XIT frequency: always initialize all five digits.
  int32_t shift = (FREQ.item & XITItem) ? VFO.XIT :
                  (FREQ.item & RITItem) ? VFO.RIT : 0;
  int64_t hz = (int64_t)shift * 10;
  if (hz > 9990) hz = 9990;
  if (hz < -9990) hz = -9990;
  buf[len] = hz < 0 ? '-' : '+';
  DecToString(&buf[len+1], 4, (int32_t)(hz < 0 ? -hz : hz));
  len += 5;
  
  // P4 RIT 0:OFF / 1:ON
  if (FREQ.item & RITItem)
  {
    buf[len ++] = '1';
  }
  else
  {
    buf[len ++] = '0';
  }
  
  // P5 XIT
  if (FREQ.item & XITItem)
    buf[len ++] = '1';          //BG6RDF
  else
    buf[len ++] = '0';
  
  // P6 P7 Memory channel number
  buf[len ++] = ' ';
  buf[len ++] = (FREQ.numOfmem % 100 / 10) + 0x30;
  buf[len ++] = (FREQ.numOfmem % 10) + 0x30;
  
  // P8 0:RX  1:TX
  if( RF_IsRx() )
  {
    buf[len ++] = '0';
  }
  else
  {
    buf[len ++] = '1';
  }
  
  // P9 Operating mode 1:LSB 2:RADIO_USB 3:CW
  if( RADIO.mode == LSB)
  {
    buf[len ++] = '1';
  }
  else if(RADIO.mode == RADIO_USB)
  {
    buf[len ++] = '2';
  }
  else
  {
    buf[len ++] = '3';
  }
  
  // P10 Function (refer to the FR/FT commands) 0:VFOA 1:VFOB 2:Mem
  if(FREQ.item & VFOItem)
  {
    if( FREQ.item & VFOAItem )
    {
      buf[len ++] = '0';
    }
    else
    {
      buf[len ++] = '1';
    }
  }
  else
  {
    buf[len ++] = '2';
  }
  
  // P11 Scan status (refer to the SC command) 0: Scan OFF
  buf[len ++] = '0';
  
  // P12 0: Simplex operation 1: Split operation
  buf[len ++] = '0';
  
  // P13 
  buf[len ++] = '0';
  
  // P14 
  buf[len ++] = '0';
  buf[len ++] = '0';
  
  // P15
  buf[len ++] = '0';
  
  buf[len ++] = ';';
  
  UartTx(buf, len);
}

void Kenwood_MemoryDataAnswer()
{
  /* M4 reply exceeds 40 bytes; keep capacity above the fixed response. */
  uint8_t buf[64];
  uint8_t len = 0;
  
  buf[len ++] = 'M';
  buf[len ++] = '4';
  
  // P1 0: Simplex  1: Split
  buf[len ++] = '0';
  
  // P2 P3 Channel number (refer to the MC command)
  buf[len ++] = ' ';
  buf[len ++] = (FREQ.numOfmem % 100 / 10) + 0x30;
  buf[len ++] = (FREQ.numOfmem % 10) + 0x30;
  
  // P4 frequency 
  buf[len ++] = '0';
  buf[len ++] = '0';
  buf[len ++] = '0';
  DecToString(&buf[len], 7, (int32_t)FREQ.val);
  len += 7;
  buf[len ++] = '0';
  
  // P5 Operating mode 1:LSB 2:RADIO_USB 3:CW
  if( RADIO.mode == LSB)
  {
    buf[len ++] = '1';
  }
  else if(RADIO.mode == RADIO_USB)
  {
    buf[len ++] = '2';
  }
  else
  {
    buf[len ++] = '3';
  }
  
  // P6 Data mode
  buf[len ++] = '0';
  
  // P7
  buf[len ++] = '0';
  
  // P8  Tone frequency
  buf[len ++] = '0';
  buf[len ++] = '0';
 
  // P9  CTCSS frequency
  buf[len ++] = '0';
  buf[len ++] = '0';
  
  // P10
  buf[len ++] = '0';
  buf[len ++] = '0';
  buf[len ++] = '0';
  
  // P11
  buf[len ++] = '0';
  
  // P12
  buf[len ++] = '0';
  
  // P13
  for(uint8_t i=0; i<9; i++)
  {
    buf[len ++] = '0';
  }
  
  // P14
  buf[len ++] = '0';
  buf[len ++] = '0';
  
  // P15
  buf[len ++] = '0';
  
  // P16
  for(uint8_t i=0; i<8; i++)
  {
    buf[len ++] = '0';
  }
  
  buf[len ++] = ';';
  
  UartTx(buf, len);
}

void Kenwood_VMSwithced(FREQ_ItemDef item)
{
  if ( RF_IsTx() || AIMgr.item & MENUSETItem || AIMgr.item & MEMSETItem)
  {
    return;
  }
  
  if (FREQ.item & VFOItem) VFO_Save();
  if (item & VFOAItem)
  {
    FREQ.item &= ~MEMItem;
    FREQ.item |= VFOItem;
    FREQ.item &= ~VFOBItem;
    FREQ.item |= VFOAItem;
    oled_vfo("VFO/A ");
    FREQ.numOfbaud = VFO.CurrBaudOfVfoA;
    VFO_Get();
  }
  else if(item & VFOBItem)
  {
    FREQ.item &= ~MEMItem;
    FREQ.item |= VFOItem;
    FREQ.item &= ~VFOAItem;
    FREQ.item |= VFOBItem;
    oled_vfo("VFO/B ");
    FREQ.numOfbaud = VFO.CurrBaudOfVfoB;
    VFO_Get();
  }
  else
  {
    FREQ.item &= ~VFOItem;
    FREQ.item |= MEMItem;
    MEM_Get();
  }

  DRMgr.item |= RADIOItem;  // 更新模式
  DRMgr.item |= FREQItem;   // 更新主频和波段
  DRMgr.item |= FILItem;
}

void Kenwood_VMAnswer()
{
  uint8_t buf[15];
  uint8_t len = 0;
  
  buf[ len++ ] = 'F';
  buf[ len++ ] = 'R';
  if (FREQ.item & VFOAItem)
  {
    buf[ len++ ] = '0';
  }
  else if(FREQ.item & VFOBItem)
  { 
    buf[ len++ ] = '1';
  }
  else
  {
    buf[ len++ ] = '2';
  }
  buf[ len++ ] = ';';
  UartTx(buf, len);
}

bool Kenwood_ModeSwithced(RADIO_ModeDef mode)
{
  if ((AIMgr.item & MENUSETItem) || RF_IsTx() ||
      (mode != LSB && mode != RADIO_USB && mode != CW))
  {
    return false;
  }
  
  if( mode == CW )
  {
    if( CWMode == CWA )
    {
      RADIO.mode = CWA;
    }
    else
    {
      RADIO.mode = CWB;
      keyer_auto_setup();
    }
  }
  else
  {
    RADIO.mode = mode;
  }
  
  if( AIMgr.item & MEMSETItem)
  {
    DRMgr.item |= MEMSETItem;
  }
  else
  {
    DRMgr.item |= FREQItem;   // 更新主频
  }
  DRMgr.item |= RADIOItem;
  DRMgr.item |= FILItem;
  
  return true;
}

//RIT frequency down      BG6RDF
void Kenwood_RITSetDown(int32_t val)
{
  if ( RF_IsTx() || AIMgr.item & MENUSETItem || AIMgr.item & MEMSETItem)
  {
    return;
  }
  
  if( FREQ.item & RITItem )
  {
    int64_t offset = (int64_t)VFO.RIT - val / 10;
    VFO.RIT = offset > 999 ? 999 : offset < -999 ? -999 : (int32_t)offset;
    DRMgr.item |= FREQItem;
  }
}

//RIT frequency up      BG6RDF
void Kenwood_RITSetUp(int32_t val)
{
  if ( RF_IsTx() || AIMgr.item & MENUSETItem || AIMgr.item & MEMSETItem)
  {
    return;
  }
  
  if( FREQ.item & RITItem )
  {
    int64_t offset = (int64_t)VFO.RIT + val / 10;
    VFO.RIT = offset > 999 ? 999 : offset < -999 ? -999 : (int32_t)offset;
    DRMgr.item |= FREQItem;
  }
}

//XIT frequency down      BG6RDF
void Kenwood_XITSetDown(int32_t val)
{
  if ( RF_IsTx() || AIMgr.item & MENUSETItem || AIMgr.item & MEMSETItem)
  {
    return;
  }
  
  if( FREQ.item & XITItem )
  {
    int64_t offset = (int64_t)VFO.XIT - val / 10;
    VFO.XIT = offset > 999 ? 999 : offset < -999 ? -999 : (int32_t)offset;
    DRMgr.item |= FREQItem;
  }
}

//XIT frequency up      BG6RDF
void Kenwood_XITSetUp(int32_t val)
{
  if ( RF_IsTx() || AIMgr.item & MENUSETItem || AIMgr.item & MEMSETItem)
  {
    return;
  }
  
  if( FREQ.item & XITItem )
  {
    int64_t offset = (int64_t)VFO.XIT + val / 10;
    VFO.XIT = offset > 999 ? 999 : offset < -999 ? -999 : (int32_t)offset;
    DRMgr.item |= FREQItem;
  }
}

void Kenwodd_MemSet(uint8_t mem)
{
  if (mem >= SIZE_OF_MEM || RF_IsTx() || AIMgr.item) return;
  FREQ.numOfmem = mem;
  if (FREQ.item & MEMItem) {
    MEM_Get();
    DRMgr.item |= FREQItem | RADIOItem | FILItem;
  }
}

void Kenwood_VFOAAnswer()
{
  uint8_t buf[15];
  uint8_t len = 0;
  
  buf[ len++ ] = 'F';
  buf[ len++ ] = 'A';
  buf[ len++ ] = '0';
  buf[ len++ ] = '0';
  buf[ len++ ] = '0';
  DecToString(&buf[len], 7, (int32_t)(((FREQ.item & VFOItem) && (FREQ.item & VFOAItem)) ?
              FREQ.val : VFO.VFOA[VFO.CurrBaudOfVfoA].freq));
  len += 7;    
  buf[ len++ ] = '0';
  buf[ len++ ] = ';';
  UartTx(buf, len);
}

void Kenwood_VFOBAnswer()
{
  uint8_t buf[15];
  uint8_t len = 0;
  
  buf[ len++ ] = 'F';
  buf[ len++ ] = 'B';
  buf[ len++ ] = '0';
  buf[ len++ ] = '0';
  buf[ len++ ] = '0';
  DecToString(&buf[len], 7, (int32_t)(((FREQ.item & VFOItem) && (FREQ.item & VFOBItem)) ?
              FREQ.val : VFO.VFOB[VFO.CurrBaudOfVfoB].freq));
  len += 7;    
  buf[ len++ ] = '0';
  buf[ len++ ] = ';';
  UartTx(buf, len);
}

bool Kenwood_VFOSet(int32_t freq)
{
  if (RF_IsTx() || AIMgr.item & MENUSETItem || AIMgr.item & MEMSETItem)
    return false;

  if (freq < 0 || !Frequency_Set((uint32_t)freq))
    return false;

  DRMgr.item |= FREQItem;
  return true;
}

/* Change the addressed VFO without retuning a different active VFO. */
static bool set_addressed_vfo(bool b, uint32_t frequency)
{
  if (RF_IsTx() || AIMgr.item) return false;
  bool active = (FREQ.item & VFOItem) && (FREQ.item & (b ? VFOBItem : VFOAItem));
  uint8_t selected = active ? FREQ.numOfbaud :
                     b ? VFO.CurrBaudOfVfoB : VFO.CurrBaudOfVfoA;
  if (!fx9a_tuning_allowed(ContinuousTuning_Enabled(), selected, frequency,
                           BAUD, SIZE_OF_BAUD)) return false;
  if (active) {
    if (!Kenwood_VFOSet((int32_t)frequency)) return false;
    VFO_Save();
  } else {
    uint8_t band = frequency_band(frequency, BAUD, SIZE_OF_BAUD);
    VFO_SaveInfo *entry = b ? &VFO.VFOB[band] : &VFO.VFOA[band];
    entry->freq = frequency;
    if (b) VFO.CurrBaudOfVfoB = band; else VFO.CurrBaudOfVfoA = band;
  }
  return true;
}
static bool cat_mutates(const uint8_t *p, uint8_t len)
{
  uint16_t command = (uint16_t)p[0] << 8 | p[1];
  switch (command) {
  case ('R' << 8) | 'C': case ('R' << 8) | 'D': case ('R' << 8) | 'U':
  case ('T' << 8) | 'X': return true;
  case ('F' << 8) | 'A': case ('F' << 8) | 'B': case ('F' << 8) | 'R':
  case ('M' << 8) | 'C': case ('M' << 8) | 'D': case ('K' << 8) | 'S':
  case ('A' << 8) | 'G': case ('B' << 8) | 'D': case ('B' << 8) | 'U':
  case ('R' << 8) | 'T': case ('X' << 8) | 'T': return len > 2;
  default: return false;
  }
}

void Kenwood_AFGainSet(uint8_t vol)
{
  if ( RF_IsTx() || AIMgr.item & MENUSETItem || AIMgr.item & MEMSETItem)
  {
    return;
  }
  // 软件界面0-100：发送数据0-255
  // 音量0-60
  uint16_t tmp = ((uint32_t)vol * 60u + 127u) / 255u;
  VOL.val = tmp;
  DRMgr.item |= VOLItem;
}

void Kenwood_AFGainAnswer()
{
  uint8_t buf[15];
  uint8_t len = 0;
  
  buf[ len++ ] = 'A';
  buf[ len++ ] = 'G';
  buf[ len++ ] = '0';
  uint16_t tmp = ((uint32_t)(VOL.val > 60 ? 60 : VOL.val) * 255u + 30u) / 60u;
  DecToString(&buf[len], 3, (int32_t)tmp);
  len += 3;    
  buf[ len++ ] = ';';
  UartTx(buf, len);
}

void Kenwood_MemoryChannelAnswer()
{
  uint8_t buf[15];
  uint8_t len = 0;
  
  buf[ len++ ] = 'M';
  buf[ len++ ] = 'C';
  buf[ len++ ] = ' ';
  DecToString(&buf[len], 2, (int32_t)FREQ.numOfmem);
  len += 2;
  buf[ len++ ] = ';';
  UartTx(buf, len);
}

void Kenwood_ModeStauteAnswer()
{
  uint8_t buf[15];
  uint8_t len = 0;
  
  buf[ len++ ] = 'M';
  buf[ len++ ] = 'D';
  DecToString(&buf[len], 1, RADIO.mode == LSB ? 1 :
              RADIO.mode == RADIO_USB ? 2 : 3);
  len += 1;
  buf[ len++ ] = ';';
  UartTx(buf, len);
}

void Kenwodd_SMeterAnswer()
{
  uint8_t buf[15];
  uint8_t len = 0;
  
  buf[ len++ ] = 'S';
  buf[ len++ ] = 'M';
  buf[ len++ ] = '0';
  if (RF_IsRx())
  {
    DecToString(&buf[len], 4, (int32_t)rx_grid_old);
  }
  else
  {
    DecToString(&buf[len], 4, (int32_t)rf_grid_old);
  }
  len += 4;
  buf[ len++ ] = ';';
  UartTx(buf, len);
}

void Kenwood_SWRMeterAnswer()
{
  uint8_t buf[15];
  uint8_t len = 0;
  
  buf[ len++ ] = 'R';
  buf[ len++ ] = 'M';
  buf[ len++ ] = '1'; // 1: SWR
  DecToString(&buf[len], 4, (int32_t)swr_grid_old);
  len += 4;
  buf[ len++ ] = ';';
  UartTx(buf, len);
}

void Kenwodd_KeyingSpeedAnswer()
{
  uint8_t buf[15];
  uint8_t len = 0;
  
  buf[ len++ ] = 'K';
  buf[ len++ ] = 'S';
  DecToString(&buf[len], 3, (int32_t)WPM.val);
  len += 3;
  buf[ len++ ] = ';';
  UartTx(buf, len);
}
//len : 指令及数据, 末尾的分号不计算在len内    BG6RDF
volatile uint32_t CatMalformedCount;

void Kenwood_CmdParser(uint8_t *pBuf, uint8_t len)
{
  Splash_Cancel();
  if (!fx9a_cat_valid_frame(pBuf, len)) {
    ++CatMalformedCount;
    UartTx((uint8_t *)"?;", 2);
    return;
  }
  if (pBuf[0] == 'R' && pBuf[1] == 'X') Tune_Stop();
  if (cat_mutates(pBuf, len)) {
    if (Tune_IsActive()) { Tune_Stop(); UartTx((uint8_t *)"?;", 2); return; }
    if (RF_IsTx() || AIMgr.item) { UartTx((uint8_t *)"?;", 2); return; }
  }
  uint32_t tmp = 0;
  uint8_t buf[15] = {0};
  
  // 设置和读取电源开关状态
  if(pBuf[0] == 'P' && pBuf[1] == 'S')
  {
    if( len > 2)
    {
      // 0: Power OFF ; 1: Power ON ; 9: Power OFF (low current mode)
      UartTx("PS1;", 4);        //BG6RDF
    }
    else
    {
      UartTx("PS1;", 4);
    }
  }
  // 
  else if(pBuf[0] == 'A' && pBuf[1] == 'I')
  {
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("AI0;", 4); // AI OFF
    }
  }
  // 读取发送器的状态
  else if(pBuf[0] == 'I' && pBuf[1] == 'F')
  {
    Kenwood_BuildTransceiverStatus();
  }
  // 设置频率波段
  else if((pBuf[0] == 'B' && pBuf[1] == 'D') || (pBuf[0] == 'B' && pBuf[1] == 'U'))
  {
    //Sets a frequency band.
    if (len > 2)
    {
      tmp = StringToDec(&pBuf[2], 2);
      Kenwood_BaudSet(tmp);
    }
  }
  else if(pBuf[0] == 'B' && pBuf[1] == 'Y')
  {
    // Reads the busy signal status.
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("BY10;", 5);       //BG6RDF
    }
  }
  else if(pBuf[0] == 'C' && pBuf[1] == 'H')
  {
   // 0: Move the MULTI/CH encoder 1 step up ;1: Move the MULTI/CH encoder 1 step down
   if (len > 2)
   {
     if(pBuf[2] == '1')
     {
     
     }
     else
     {
      
     }
   }
  }
  // 设置或读取VFOA/VFOB的频率
  else if(pBuf[0] == 'F' && pBuf[1] == 'A')
  {
    // Sets or reads the VFO A/ VFO B frequency
    if( len > 2)
    {
      tmp = StringToDec(&pBuf[2], 11);// Frequency (11 digits in Hz); eg.00014195000 for 14.195 MHz
      if (set_addressed_vfo(false, tmp / 10))
      {
         Kenwood_VFOAAnswer();
      }  
    }
    else
    {
      Kenwood_VFOAAnswer();
    }
  }
  else if(pBuf[0] == 'F' && pBuf[1] == 'B')
  {
    // Sets or reads the VFO A/ VFO B frequency
    if( len > 2)
    {
      tmp = StringToDec(&pBuf[2], 11);// Frequency (11 digits in Hz); eg.00014195000 for 14.195 MHz
      if (set_addressed_vfo(true, tmp / 10))
      {
         Kenwood_VFOBAnswer();
      } 
    }
    else
    {
      Kenwood_VFOBAnswer();
    }
  }
  // 选择或读取VFO 或 寄存器通道
  else if(pBuf[0] == 'F' && pBuf[1] == 'R')
  {
    // Selects or reads the VFO or Memory channel
    if (len > 2)
    {
      if (pBuf[2] == '0') // VFOA
      {
        Kenwood_VMSwithced(VFOAItem);
      }
      else if (pBuf[2] == '1')  // VFOB
      {
        Kenwood_VMSwithced(VFOBItem);
      }
      else  // MEM
      {
        Kenwood_VMSwithced(MEMItem);
      }
      
    }
    else
    {
      Kenwood_VMAnswer();
    }
  }
  else if(pBuf[0] == 'F' && pBuf[1] == 'T')
  {
    // Selects or reads the VFO or Memory channel
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("FT0;", 4); // VFO A
    }
  }
  else if(pBuf[0] == 'F' && pBuf[1] == 'L')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("FL1;", 4); // 1: IF Filter A
    }
  }
  else if(pBuf[0] == 'F' && pBuf[1] == 'V')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("FV1.00;", 7); // 1: Firmware Version
    }
  }
  else if(pBuf[0] == 'D' && pBuf[1] == 'A')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("DA0;", 4); // 0: DATA mode OFF
    }
  }
  else if(pBuf[0] == 'F' && pBuf[1] == 'S')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("FS0;", 4); // 0: Fine Tuning Funciton Off
    }
  }
  else if(pBuf[0] == 'N' && pBuf[1] == 'B')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("NB0;", 4); // 0: NB OFF
    }
  }
  else if(pBuf[0] == 'N' && pBuf[1] == 'R')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("NR0;", 4); // 0: NR OFF
    }
  }
  else if(pBuf[0] == 'P' && pBuf[1] == 'A')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("PA00;", 5); // 0: Pre-amp Off
    }
  }
  else if(pBuf[0] == 'P' && pBuf[1] == 'R')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("PR0;", 4); // 0: Speech OFF
    }
  }
  else if(pBuf[0] == 'R' && pBuf[1] == 'A')
  {
    // Sets and reads the RF Attenuator status. 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("RA0000;", 7);  // 00: ATT OFF
    }
  }
  else if(pBuf[0] == 'V' && pBuf[1] == 'X')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("VX0;", 4); // 0: VOX OFF
    }
  }
  else if(pBuf[0] == 'B' && pBuf[1] == 'C')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("BC0;", 4); // 0: Beat Cancel OFF
    }
  }
  else if(pBuf[0] == 'C' && pBuf[1] == 'A')
  {
    /* CA0; cancels TUNE, CA1; starts it, CA; queries it.
     * Invalid frames do not trigger RF transmission.
     */
    if (len == 3 && pBuf[2] == '0') Tune_Stop();
    else if (len == 3 && pBuf[2] == '1') Tune_Start();
    if (len == 2 || (len == 3 && (pBuf[2] == '0' || pBuf[2] == '1')))
      UartTx(Tune_IsActive() ? (uint8_t *)"CA1;" : (uint8_t *)"CA0;", 4);
  }
  else if(pBuf[0] == 'I' && pBuf[1] == 'D')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("ID021;", 6); // TS-590S
    }
  }
  else if(pBuf[0] == 'T' && pBuf[1] == 'O')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("TO0;", 4); // 0: Tone OFF
    }
  }
  else if(pBuf[0] == 'T' && pBuf[1] == 'N')
  {
    // Sets and reads the Tone frequency. 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("TN00;", 5); // 
    }
  }
  else if(pBuf[0] == 'C' && pBuf[1] == 'T')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("CT0;", 4); // 0: CTCSS OFF
    }
  }
  else if(pBuf[0] == 'C' && pBuf[1] == 'N')
  {
    // Sets and reads the CTCSS frequency 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("CN00;", 5); // 0: CTCSS OFF
    }
  }
  else if(pBuf[0] == 'T' && pBuf[1] == 'S') 
  {
    // Sets and reads the TF-Set status
    if( len > 2 )
    {
//      if( pBuf[2] == '1') // 0: TF-Set OFF ; 1: TF-Set ON
//      {
//        KEY_SoftwareSet(5, keyLong);
//      }
//      else
//      {
//        KEY_SoftwareSet(5, keyShot);
//      } 
    }
    else
    {
      buf[0] = 'T';
      buf[1] = 'S';
//      if( FREQ.item & TSItem)
//      {
//        buf[2] = '1';
//      }
//      else
//      {
//        buf[2] = '0';
//      }
      buf[2] = '0';
      buf[3] = ';';
      UartTx(buf, 4);
    }
  }
  else if(pBuf[0] == 'M' && pBuf[1] == 'F')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("MF0;", 4); // 0: Menu A
    }
  }
  else if(pBuf[0] == 'A' && pBuf[1] == 'C')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("AC000;", 6); // 0:
    }
  }
  else if(pBuf[0] == 'N' && pBuf[1] == 'T')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("NT00;", 5); // 0: Notch OFF  0: Normal
    }
  }
  // 音量控制
  else if(pBuf[0] == 'A' && pBuf[1] == 'G')
  {
    // Sets or reads the AF gain
    if( len > 3)
    {
      tmp = StringToDec(&pBuf[3], 3);
      Kenwood_AFGainSet(tmp);
    }
    else
    {
      Kenwood_AFGainAnswer(); // 
    }
  }
  else if(pBuf[0] == 'R' && pBuf[1] == 'G')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("RG000;", 6); // 
    }
  }
  else if(pBuf[0] == 'G' && pBuf[1] == 'C')
  {
    // Sets or reads the AGC 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("GC0;", 4); // 
    }
  }
  else if(pBuf[0] == 'P' && pBuf[1] == 'C')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("PC005;", 6); // 005 ~ 100: SSB/ CW/ FM/ FSK 
    }
  }
  else if(pBuf[0] == 'M' && pBuf[1] == 'G')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("MG000;", 6); // The microphone gain
    }
  }
  // 读取寄存器通道的数据
  else if(pBuf[0] == 'M' && pBuf[1] == 'R')
  {
    // Reads the Memory channel data.
    if (len == 4 && pBuf[2] == '0' && pBuf[3] == '1')
    {
      Kenwood_MemoryDataAnswer();
    }
  }
  else if(pBuf[0] == 'N' && pBuf[1] == 'L')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("NL001;", 6); // 001 ~ 010
    }
  }
  else if(pBuf[0] == 'V' && pBuf[1] == 'G')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("VG000;", 6); // the VOX Gain 
    }
  }
  else if(pBuf[0] == 'V' && pBuf[1] == 'D')
  {
    // 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("VD0000;", 7); // the VOX Gain 
    }
  }
   // 读取RX和TX的电平指示格子
  else if(pBuf[0] == 'S' && pBuf[1] == 'M')
  {
    // Reads the S-meter value. 
    // The SM command reads the S-meter during reception and the RF (power) meter during transmission.
    if( pBuf[2] == '0' )
    {
      Kenwodd_SMeterAnswer(); // 0000 ~ 0030: S-meter value
    }
  }
  else if(pBuf[0] == 'S' && pBuf[1] == 'Q')
  {
    // 未使用
    if( len > 3)
    {
    
    }
    else
    {
      UartTx("SQ0000;", 7); // the squelch value
    }
  }
  else if(pBuf[0] == 'Q' && pBuf[1] == 'R')
  {
    // 未使用
    if( len > 3)
    {
    
    }
    else
    {
      UartTx("QR00;", 5); // Quick Memory channel data
    }
  }
  else if(pBuf[0] == 'I' && pBuf[1] == 'S')
  {
    // Sets and reads the DSP Filter Shift 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("IS 0000;", 8); // 
    }
  }
  // 设置和读取电键键速
  else if(pBuf[0] == 'K' && pBuf[1] == 'S')
  {
    // Sets and reads the Keying speed
    if( len > 2 )
    {
      tmp = StringToDec(&pBuf[2], 3); // 004 ~ 060 (in steps of 1)
      WPM.val = tmp < 4u ? 4u : tmp > 60u ? 60u : tmp;
      DRMgr.item |= WPMSETItem;
    }
    else
    {
      Kenwodd_KeyingSpeedAnswer();
    }
  }
  else if(pBuf[0] == 'S' && pBuf[1] == 'D')
  {
    // Sets and reads the CW break-in time delay. 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("SD0000;", 7); // 
    }
  }
  else if(pBuf[0] == 'A' && pBuf[1] == 'N')
  {
    // Selects the antenna connector ANT1/ ANT2 未使用
    if( len > 2)
    {
    
    }
    else
    {
      UartTx("AN000;", 6); // 
    }
  }
  else if(pBuf[0] == 'K' && pBuf[1] == 'Y')
  {
    // Converts the entered characters into morse code while keying.
    if( len == 2 )
    {
      UartTx((uint8_t *)"KY0;", 4);
    }
    else if( len > 3 )
    {
      
    }
  }
  // 设置和读取寄存器通道号
  else if(pBuf[0] == 'M' && pBuf[1] == 'C')
  {
    // Sets and reads the Memory Channel number
    if( len > 2 )
    {
      tmp = StringToDec(&pBuf[len == 5 ? 3 : 2], 2);
      Kenwodd_MemSet(tmp);
    }
    else
    {
      Kenwood_MemoryChannelAnswer();
    }
  }
  // 设置和读取操作模式
  else if(pBuf[0] == 'M' && pBuf[1] == 'D')
  {
    // Sets and reads the operating mode status.
    if( len > 2 )
    {
      if (Kenwood_ModeSwithced(pBuf[2] == '3' ? CW : (RADIO_ModeDef)(pBuf[2] - '0')))
      {
        Kenwood_ModeStauteAnswer();
      }
    }
    else
    {
      Kenwood_ModeStauteAnswer();
    }
  }
  else if(pBuf[0] == 'R' && pBuf[1] == 'C')
  {
    // Clears the RIT/XIT frequency. -注：处于RIT/XIT模式时，起作用
    if (FREQ.item & RITItem)    //BG6RDF
      VFO.RIT=0;
    if (FREQ.item & XITItem)
      VFO.XIT=0;
    DRMgr.item |= FREQItem;
  }
  // 读取
  else if(pBuf[0] == 'R' && pBuf[1] == 'M')
  {
    // Sets and reads the Meter function.
    if( len > 2 )
    {
    }
    else
    {
      Kenwood_SWRMeterAnswer(); // 0000 ~ 0030: Meter value in dots
    }
  }
  else if(pBuf[0] == 'R' && pBuf[1] == 'D')
  {
    // Sets and reads the RIT/XIT frequency Down
    if( len > 2 )
    {
      tmp = StringToDec(&pBuf[2], 5); // 00000 ~ 99999: Frequency (in Hz)
      if (FREQ.item & RITItem)
        Kenwood_RITSetDown(tmp);      //BG6RDF
      if (FREQ.item & XITItem)
        Kenwood_XITSetDown(tmp);
    }
    else
    {
      Kenwood_RITSetDown(10);
      Kenwood_XITSetDown(10);
    }
  }
  else if(pBuf[0] == 'R' && pBuf[1] == 'U')
  {
    // Sets and reads the RIT/XIT frequency Up
    if( len > 2 )
    {
      tmp = StringToDec(&pBuf[2], 5); // 00000 ~ 99999: Frequency (in Hz)
      if (FREQ.item & RITItem)
        Kenwood_RITSetUp(tmp);      //BG6RDF
      if (FREQ.item & XITItem)
        Kenwood_XITSetUp(tmp);
    }
    else
    {
      Kenwood_RITSetUp(10);
      Kenwood_XITSetUp(10);
    }
  }
  else if(pBuf[0] == 'R' && pBuf[1] == 'T') 
  {
    // Sets and reads the RIT function status.
    if( len > 2 )
    {
      if( pBuf[2] == '1') // 0: RIT OFF ; 1: RIT ON
      {
        KEY_SoftwareSet(6, keyLong);
      }
      else
      {
        KEY_SoftwareSet(6, keyShot);
      }
    }
    else
    {
      buf[0] = 'R';
      buf[1] = 'T';
      if( FREQ.item & RITItem)
      {
        buf[2] = '1';
      }
      else
      {
        buf[2] = '0';
      }
      buf[3] = ';';
      UartTx(buf, 4);
    }
  }
  else if(pBuf[0] == 'R' && pBuf[1] == 'X') 
  {
    // Sets the receiver function status.
    if( RADIO.mode == RADIO_USB || RADIO.mode == LSB )
    {
      RF_ToRx();
    }
  }
  else if(pBuf[0] == 'T' && pBuf[1] == 'X') 
  {
    // Sets the transmission mode.
    if (pBuf[2] == '0')
    {
      if( RADIO.mode == RADIO_USB || RADIO.mode == LSB )
      {
        RF_ToTx();
      }
    }
  }
  else if(pBuf[0] == 'X' && pBuf[1] == 'T')     //BG6RDF
  {
    // Sets and reads the XIT function status.
    if( len > 2 )
    {
      if( pBuf[2] == '1') // 0: XIT OFF ; 1: XIT ON
      {
        if((FREQ.item & VFOItem) && (AIMgr.item <= 0) && !(FREQ.item & XITItem))
          KEY_SoftwareSet(5, keyShot);          //进入XIT
      }
      else
      {
        if((FREQ.item & VFOItem) && (AIMgr.item <= 0) && (FREQ.item & XITItem))
          KEY_SoftwareSet(5, keyShot);          //退出XIT
      }
    }
    else
    {
      buf[0] = 'X';
      buf[1] = 'T';
      if( FREQ.item & XITItem)
      {
        buf[2] = '1';
      }
      else
      {
        buf[2] = '0';
      }
      buf[3] = ';';
      UartTx(buf, 4);
    }
  }
  
  else { UartTx((uint8_t *)"?;", 2); }

}