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
typedef struct {
  MEM_AttrDef memories[SIZE_OF_MEM];
  VFO_SaveDef vfo;
  MENU_AttrDef menu;
  FIL_FuncDef filter;
  uint8_t volume, attenuator, wpm;
} SettingsSnapshot;
static SettingsSnapshot snapshot, saved;
static bool saved_valid;
static uint8_t block[256];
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
/* Read aligned bank chunks; never depend on crossing a 256-byte bank. */
static bool read_records(uint16_t addr, void *dest, unsigned count, unsigned size)
{
  uint8_t *out = dest;
  while (count) {
    unsigned n = (256u - (addr & 255u)) / 8u;
    if (n > count) n = count;
    if (!transfer(false, addr, block, n * 8u)) return false;
    for (unsigned i = 0; i < n; ++i)
      memcpy(out + i * size, block + i * 8u, size);
    out += n * size; addr += n * 8u; count -= n;
  }
  return true;
}
static bool write_changed(uint16_t addr, void *value, void *old, uint16_t size)
{
  if (saved_valid && !memcmp(value, old, size)) return true;
  if (!transfer(true, addr, value, size)) {
    /* A failed page may have partially changed: force a full retry. */
    saved_valid = false;
    return false;
  }
  memcpy(old, value, size);
  return true;
}
static bool payload(bool write)
{
  _Static_assert(sizeof(MEM_AttrDef) == 6, "legacy memory ABI");
  _Static_assert(sizeof(VFO_SaveInfo) == 5, "legacy VFO ABI");
  _Static_assert(sizeof(MENU_AttrDef) == 44, "legacy menu ABI");
  _Static_assert(sizeof(FIL_FuncDef) == 1, "legacy filter ABI");
#define FIELD(addr, value) do { \
    if (write ? !write_changed((addr), &snapshot.value, &saved.value, sizeof(snapshot.value)) \
              : !transfer(false, (addr), &snapshot.value, sizeof(snapshot.value))) return false; \
  } while (0)
  if (write) {
    for (unsigned i = 0; i < SIZE_OF_MEM; ++i) FIELD(E2P_ADDR_MEM + i * 8, memories[i]);
    for (unsigned i = 0; i < SIZE_OF_BAUD; ++i) {
      FIELD(E2P_ADDR_VFOA + i * 8, vfo.VFOA[i]);
      FIELD(E2P_ADDR_VFOB + i * 8, vfo.VFOB[i]);
    }
  } else {
    if (!read_records(E2P_ADDR_MEM, snapshot.memories, SIZE_OF_MEM, sizeof(MEM_AttrDef)) ||
        !read_records(E2P_ADDR_VFOA, snapshot.vfo.VFOA, SIZE_OF_BAUD, sizeof(VFO_SaveInfo)) ||
        !read_records(E2P_ADDR_VFOB, snapshot.vfo.VFOB, SIZE_OF_BAUD, sizeof(VFO_SaveInfo))) return false;
  }
  FIELD(E2P_ADDR_A_BAUD, vfo.CurrBaudOfVfoA);
  FIELD(E2P_ADDR_B_BAUD, vfo.CurrBaudOfVfoB);
  FIELD(E2P_ADDR_RIT, vfo.RIT);
  FIELD(E2P_ADDR_XIT, vfo.XIT);
  FIELD(E2P_ADDR_FIL, filter);
  FIELD(E2P_ADDR_VOL, volume);
  FIELD(E2P_ADDR_ATT, attenuator);
  FIELD(E2P_ADDR_PWM, wpm);
  FIELD(E2P_ADDR_MENU, menu);
#undef FIELD
  return true;
}
static SettingsResult read_settings(bool apply)
{
  uint8_t marker;
  saved_valid = false;
  diagnostic(SETTINGS_FAULT_NONE, 0);
  if (!transfer(false, E2P_ADDR_SAVE, &marker, 1)) return SETTINGS_IO_ERROR;
  if (marker != 0x5a) return SETTINGS_EMPTY;
  if (!payload(false)) return SETTINGS_IO_ERROR;
  saved = snapshot;
  saved_valid = true;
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
  if (!saved_valid) {
    uint8_t marker = 0x5a;
    if (!transfer(true, E2P_ADDR_SAVE, &marker, 1)) return false;
  }
  saved_valid = true;
  return true;
}
