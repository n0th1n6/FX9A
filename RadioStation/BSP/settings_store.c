#include <stdint.h>
#include "cmsis_gcc.h"
#include "settings_store.h"
#include "radio_state.h"
#include "bsp_24lc16.h"
#include <string.h>

volatile SettingsDiagnostic Settings_LastDiagnostic;

static void diagnostic(SettingsFault fault, uint16_t address)
{
  Settings_LastDiagnostic =
      (SettingsDiagnostic){fault, address, 0, 0};
}

/* Legacy EEPROM layout: the 0x5a marker is the only format indicator.
 * Keep a stable snapshot while interrupts remain enabled during I2C.
 */
static struct {
  MEM_AttrDef memories[SIZE_OF_MEM];
  VFO_SaveDef vfo;
  MENU_AttrDef menu;
  FIL_FuncDef filter;
  uint8_t volume, attenuator, wpm;
} snapshot;
static void copy_live(bool capture)
{
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  if (capture) {
    memcpy(snapshot.memories, MEM, sizeof MEM);
    snapshot.vfo = VFO; snapshot.menu = MENU; snapshot.filter = FIL.func;
    snapshot.volume = VOL.val; snapshot.attenuator = ATT.val; snapshot.wpm = WPM.val;
  } else {
    memcpy(MEM, snapshot.memories, sizeof MEM);
    VFO = snapshot.vfo; MENU = snapshot.menu; FIL.func = snapshot.filter;
    VOL.val = snapshot.volume; ATT.val = snapshot.attenuator; WPM.val = snapshot.wpm;
  }
  __set_PRIMASK(primask);
}
static bool transfer(bool write, uint16_t addr, void *data, uint16_t len)
{
  bool ok = write ? e2p_write(addr, data, len)
                  : e2p_read(addr, data, len);

  if (!ok)
    diagnostic(write ? SETTINGS_FAULT_WRITE
                     : SETTINGS_FAULT_READ, addr);

  return ok;
}
static bool payload(bool write)
{
  _Static_assert(sizeof(MEM_AttrDef) == 6, "legacy memory ABI");
  _Static_assert(sizeof(VFO_SaveInfo) == 5, "legacy VFO ABI");
  _Static_assert(sizeof(MENU_AttrDef) == 44, "legacy menu ABI");
  _Static_assert(sizeof(FIL_FuncDef) == 1, "legacy filter ABI requires short enums");
#define FIELD(addr, value) do { if (!transfer(write, (addr), &(value), sizeof(value))) return false; } while (0)
  for (unsigned i = 0; i < SIZE_OF_MEM; ++i) FIELD(E2P_ADDR_MEM + i * 8, snapshot.memories[i]);
  for (unsigned i = 0; i < SIZE_OF_BAUD; ++i) {
    FIELD(E2P_ADDR_VFOA + i * 8, snapshot.vfo.VFOA[i]);
    FIELD(E2P_ADDR_VFOB + i * 8, snapshot.vfo.VFOB[i]);
  }
  FIELD(E2P_ADDR_A_BAUD, snapshot.vfo.CurrBaudOfVfoA);
  FIELD(E2P_ADDR_B_BAUD, snapshot.vfo.CurrBaudOfVfoB);
  FIELD(E2P_ADDR_RIT, snapshot.vfo.RIT);
  FIELD(E2P_ADDR_XIT, snapshot.vfo.XIT);
  FIELD(E2P_ADDR_FIL, snapshot.filter);
  FIELD(E2P_ADDR_VOL, snapshot.volume);
  FIELD(E2P_ADDR_ATT, snapshot.attenuator);
  FIELD(E2P_ADDR_PWM, snapshot.wpm);
  FIELD(E2P_ADDR_MENU, snapshot.menu);
#undef FIELD
  return true;
}
static SettingsResult read_settings(bool apply)
{
  uint8_t marker;
  if (!transfer(false, E2P_ADDR_SAVE, &marker, 1)) return SETTINGS_IO_ERROR;
  if (marker != 0x5a) return SETTINGS_EMPTY;
  if (!payload(false)) return SETTINGS_IO_ERROR;
  if (apply) copy_live(false);
  return SETTINGS_LEGACY;
}
SettingsResult Settings_Load(void)
{
  return read_settings(true);
}
SettingsResult Settings_Check(void)
{
  return read_settings(false);
}
bool Settings_Save(void)
{
  diagnostic(SETTINGS_FAULT_NONE, 0);
  copy_live(true);
  if (!payload(true)) return false;
  uint8_t marker = 0x5a;
  return transfer(true, E2P_ADDR_SAVE, &marker, 1);
}
