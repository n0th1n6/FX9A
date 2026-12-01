#ifndef FX9A_SETTINGS_STORE_H
#define FX9A_SETTINGS_STORE_H
#include <stdbool.h>
#include <stdint.h>
/* Existing record offsets remain compatible. Legacy marker at 1600; obsolete metadata ignored. */
typedef enum { SETTINGS_LEGACY, SETTINGS_VALID, SETTINGS_EMPTY,
               SETTINGS_CORRUPT, SETTINGS_IO_ERROR } SettingsResult;
/* Debugger-visible runtime diagnostics; never stored in EEPROM. */
typedef enum { SETTINGS_FAULT_NONE, SETTINGS_FAULT_WRITE,
               SETTINGS_FAULT_VERIFY_READ, SETTINGS_FAULT_VERIFY_BYTES,
               SETTINGS_FAULT_READ, SETTINGS_FAULT_METADATA,
               SETTINGS_FAULT_PAYLOAD_CRC } SettingsFault;
typedef struct {
  SettingsFault fault;
  uint16_t address;
  uint8_t expected, actual;
} SettingsDiagnostic;
extern volatile SettingsDiagnostic Settings_LastDiagnostic;
SettingsResult Settings_Load(void);
/* Validate stored bytes without applying them to the current radio state. */
SettingsResult Settings_Check(void);
bool Settings_Save(void);
#endif
