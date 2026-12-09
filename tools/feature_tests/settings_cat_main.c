#include <assert.h>
#include <stdio.h>
#include "bsp_board.h"
#include "radio_state.h"
#include "settings_store.h"
#include "splash_screen.h"
void Splash_Cancel(void) {}
#include "bsp_kenwood.h"
#include "bsp_key.h"
#include "bsp_24lc16.h"
uint32_t Get_DDSLO(uint32_t frequency);
uint32_t Get_DDSBFO(void);
static uint8_t ee[2048];
uint32_t settings_irq_mask;
static bool encoder_during_save, corrupt_write;
static bool display_off, power_removed, save_error;
void oled_ts(uint8_t *s) { save_error = !strcmp((char *)s,"ERR"); }

void oled_ascii_1608(uint8_t x, uint8_t y, uint8_t *str)
{
    (void)x;
    (void)y;
    (void)str;
}
void oled_display_off(void) { display_off = true; }
void delay_ms(uint32_t ms) { assert(ms == 100); }
void power_off(void) { power_removed = true; }
static int fail_after = -1, operations, writes;
static bool io_fail, tx, tune;
static int bytes_left = -1, bytes_written;
static unsigned stops, tx_calls;
static char reply[128];
volatile uint32_t CatMalformedCount;
uint8_t rx_grid_old, swr_grid_old, rf_grid_old;
bool e2p_read(uint16_t a, uint8_t *d, uint16_t n) {
    assert(a+n <= sizeof ee); ++operations;
    if (io_fail || (fail_after >= 0 && operations > fail_after)) return false;
    memcpy(d, ee+a, n); return true;
}
bool e2p_write(uint16_t a, uint8_t *d, uint16_t n) {
    assert(a+n <= sizeof ee); ++operations; ++writes;
    if (encoder_during_save) VOL.val = VOL.val == 51 ? 52 : 51;
    if (io_fail || (fail_after >= 0 && operations > fail_after)) return false;
    for (unsigned i=0; i<n; ++i) {
        if (bytes_left == 0) return false;
        if (bytes_left > 0) --bytes_left;
        ee[a+i] = d[i]; ++bytes_written;
    }
    if (corrupt_write) ee[a] ^= 1;
    return true;
}
bool RF_IsTx(void) { return tx; }
bool RF_IsRx(void) { return !tx; }
void RF_ToTx(void) { tx = true; ++tx_calls; }
void RF_ToRx(void) { tx = false; }
bool Tune_IsActive(void) { return tune; }
void Tune_Stop(void) { if(tune) ++stops; tune = false; tx = false; }
bool Tune_Start(void) { tune = true; tx = true; return true; }
void keyer_auto_setup(void) {}
void oled_vfo(const char *s) { (void)s; }
void KEY_SoftwareSet(uint8_t n, KEY_State state) { (void)n; (void)state; }
void UartTx(uint8_t *d, uint8_t n) {
    assert(n < sizeof reply); memcpy(reply, d, n); reply[n] = 0;
    assert(n && reply[n-1] == ';'); assert(strlen(reply) == n);
}
static void command(const char *s) {
    reply[0] = 0; Kenwood_CmdParser((uint8_t *)s, (uint8_t)strlen(s));
}
int main(void) {
    memset(ee, 0xff, sizeof ee);
    int before = writes; LOAD();
    assert(writes == before && VOL.val == 2); /* First boot is read-only. */
    assert(MENU.null1 == SPLASH_ON);
    /* Legacy reserved patterns must default ON without EEPROM writes. */
    VOL.val = 37; assert(RadioState_Save());
    for (unsigned legacy=0; legacy<3; ++legacy) {
        unsigned value = legacy == 0 ? 0 : legacy == 1 ? 0xffff : 0xa5a5;
        ee[E2P_ADDR_MENU+18] = value; ee[E2P_ADDR_MENU+19] = value>>8;
        before=writes; LOAD(); assert(writes==before && MENU.null1==value);
        assert(MENU.null1 != SPLASH_OFF);
    }
    MENU.null1=SPLASH_OFF; assert(RadioState_Save()); LOAD(); assert(MENU.null1==SPLASH_OFF);
    MENU.null1=SPLASH_ON; assert(RadioState_Save()); LOAD(); assert(MENU.null1==SPLASH_ON);
    const char splash_custom[7]="AB9XYZ";
    MENU.null2=fx9a_splash_text_encode(splash_custom); MENU.null1=SPLASH_TEXT_ON;
    assert(RadioState_Save()); LOAD();
    char splash_loaded[7]; fx9a_splash_text_decode(MENU.null1,MENU.null2,splash_loaded);
    assert(!strcmp(splash_loaded,splash_custom));
    MENU.null1=SPLASH_TEXT_OFF; assert(RadioState_Save()); LOAD();
    assert(!fx9a_splash_enabled(MENU.null1));
    fx9a_splash_text_decode(MENU.null1,MENU.null2,splash_loaded); assert(!strcmp(splash_loaded,splash_custom));
    VOL.val = 37; assert(RadioState_Save()); assert(Settings_Load() == SETTINGS_LEGACY);
    VOL.val = 0; LOAD(); assert(VOL.val == 37);
    before = writes; operations = 0;
    assert(RadioState_Save() && writes == before && operations == 0);
    VOL.val = 38; before = writes;
    assert(RadioState_Save() && writes == before + 1);
    MEM[99].freq = 712345; before = writes;
    assert(RadioState_Save() && writes == before + 1);
    operations = 0; LOAD();
    assert(operations < 20 && MEM[99].freq == 712345 && VOL.val == 38);
    VOL.val = 37; encoder_during_save = true;
    assert(RadioState_Save()); encoder_during_save = false;
    assert(Settings_Load() == SETTINGS_LEGACY && VOL.val == 37);
    settings_irq_mask = 1; assert(RadioState_Save()); assert(settings_irq_mask == 1);
    settings_irq_mask = 0;
    /* Old CRC metadata is ignored and preserved. */
    memset(ee+1152, 0xa5, 20);
    assert(Settings_Load() == SETTINGS_LEGACY);
    assert(RadioState_Save());
    for (unsigned i=1152; i<1172; ++i) assert(ee[i] == 0xa5);
    uint8_t baseline[2048]; memcpy(baseline, ee, sizeof ee);
    io_fail = true; before = writes; LOAD();
    assert(writes == before && VOL.val == 2 && !RadioState_Save());
    io_fail = false;
    VOL.val = 51;
    isRun = true; display_off = power_removed = save_error = false;
    power_button();
    assert(!isRun && display_off && power_removed);
    LOAD(); assert(VOL.val == 51);
    memcpy(ee, baseline, sizeof ee); LOAD();
    /* A failed or partially written record forces a full retry. */
    VOL.val = 51; fail_after = 0; operations = 0;
    assert(!RadioState_Save());
    assert(Settings_LastDiagnostic.fault == SETTINGS_FAULT_WRITE);
    assert(Settings_LastDiagnostic.address == 992);
    fail_after = -1; assert(RadioState_Save());
    LOAD(); assert(VOL.val == 51);
    memcpy(ee, baseline, sizeof ee); LOAD();
    MENU.rxUsbOffset = 120; bytes_left = 1;
    assert(!RadioState_Save()); bytes_left = -1;
    assert(RadioState_Save()); LOAD(); assert(MENU.rxUsbOffset == 120);
    memcpy(ee, baseline, sizeof ee); LOAD();
    /* No read-back: silent corruption remains undetected by design. */
    VOL.val = 51; corrupt_write = true;
    assert(RadioState_Save()); corrupt_write = false;
    memcpy(ee, baseline, sizeof ee); LOAD();
    RESET(); assert(MENU.null1==SPLASH_ON); fx9a_splash_text_decode(MENU.null1,MENU.null2,splash_loaded); assert(!strcmp(splash_loaded,"4G1ZYS")); assert(Settings_Load() == SETTINGS_LEGACY && VOL.val == 2);
    memcpy(ee, baseline, sizeof ee); LOAD();
    display_off = power_removed = save_error = false;
    /* Calibration region stays byte-for-byte intact. */
    for (unsigned i=1104; i<1134; ++i) assert(ee[i] == 0xff);
    for (unsigned fill=0; fill<256; ++fill) {
        memset(ee, fill, 1068); ee[1600] = 0x5a; memset(ee+1152, 0xff, 20);
        before = writes; LOAD(); assert(writes == before);
        assert(VOL.val <= 60 && WPM.val >= 4 && WPM.val <= 60);
        assert(FREQ.numOfbaud < SIZE_OF_BAUD);
        assert(FREQ.val >= BAUD[0][0] && FREQ.val <= BAUD[9][2]);
    }
    memcpy(ee, baseline, sizeof ee); LOAD();
    MENU.rxUsbOffset = 120; MENU.rxLsbOffset = -230;
    MENU.cwnloOffset = -1130; MENU.rbfo = 8999570;
    for (unsigned band=0; band<SIZE_OF_BAUD; ++band) {
        uint32_t f=BAUD[band][1];
        for (unsigned transmitting=0; transmitting<2; ++transmitting) {
            tx = transmitting; tune = false;
            RADIO.mode = (RADIO_ModeDef)2;
            assert(Get_DDSLO(f) == f*10+1500+(tx ? 0 : 120));
            assert(Get_DDSBFO() == 9001500u+(tx ? 0 : 120));
            RADIO.mode = LSB;
            assert(Get_DDSLO(f) == f*10-1500-(tx ? 0 : 230));
            assert(Get_DDSBFO() == 8998500u-(tx ? 0 : 230));
            RADIO.mode = CWA; FIL.func = W;
            assert(Get_DDSLO(f) == f*10+(tx ? 0 : 800));
            assert(Get_DDSBFO() == (tx ? 0 : 9001500u));
            FIL.func = N;
            assert(Get_DDSLO(f) == f*10-(tx ? 0 : 1130));
            assert(Get_DDSBFO() == (tx ? 0 : MENU.rbfo));
            tune = true;
            assert(Get_DDSLO(f) == f*10 && !Get_DDSBFO());
        }
    }
    tune = tx = false; FIL.func = W;
    isRun = true; io_fail = true; power_button();
    assert(isRun && save_error && !power_removed && !display_off);
    io_fail = false; power_button();
    assert(!isRun && power_removed && display_off);
    isRun = true;
    command("KY"); assert(!strcmp(reply,"KY0;"));
    command("RA"); assert(!strcmp(reply,"RA0000;"));
    command("BD99"); assert(!strcmp(reply,"?;"));
    command("BD05"); assert(FREQ.numOfbaud == 5 && VFO.CurrBaudOfVfoA == 5);
    command("MC008"); assert(FREQ.numOfmem == 8);
    command("MD3"); assert(RADIO.mode == CWA || RADIO.mode == CWB);
    command("MD"); assert(!strcmp(reply,"MD3;"));
    command("MD9"); assert(!strcmp(reply,"?;"));
    command("KS999"); assert(WPM.val == 60);
    command("KS000"); assert(WPM.val == 4);
    command("AG0999"); assert(!strcmp(reply,"?;") && VOL.val == 37);
    FREQ.item = VFOItem | VFOAItem; FREQ.numOfbaud = 3; VFO.CurrBaudOfVfoA = 3; VFO_Get();
    uint32_t active = FREQ.val;
    command("FB00014200000"); assert(FREQ.val == active && VFO.VFOB[VFO.CurrBaudOfVfoB].freq == 1420000);
    command("FB"); assert(!strcmp(reply,"FB00014200000;"));
    MENU.null = CONT_TUNE_OFF;
    command("FB00007100000"); assert(VFO.VFOB[VFO.CurrBaudOfVfoB].freq == 1420000 && FREQ.val == active);
    command("FA00014200000"); assert(FREQ.val == active);
    MENU.null = CONT_TUNE_ON;
    command("FA99999999999"); assert(FREQ.val == active && !strcmp(reply,"?;"));
    command("FA00007100000"); assert(FREQ.val == 710000);
    FREQ.item |= RITItem; VFO.RIT = 0;
    command("RU00100"); assert(VFO.RIT == 10);
    command("IF"); assert(!memcmp(reply+18,"+0100",5) && strlen(reply) == 38);
    command("RD00200"); assert(VFO.RIT == -10);
    command("IF"); assert(!memcmp(reply+18,"-0100",5));
    command("RU99999"); assert(VFO.RIT == 999);
    tx = true; command("RC"); assert(VFO.RIT == 999 && !strcmp(reply,"?;"));
    tx = false; command("RC"); assert(!VFO.RIT);
    FREQ.item = MEMItem; command("MC007"); assert(FREQ.numOfmem == 7);
    command("MC"); assert(!strcmp(reply,"MC 07;"));
    command("MC199"); assert(!strcmp(reply,"?;") && FREQ.numOfmem == 7);
    FREQ.item = VFOItem | VFOAItem; VFO_Get();
    tune = tx = true; command("FA00007200000"); assert(!tune && !tx && FREQ.val == 710000 && stops);
    tune = tx = true; command("TX0"); assert(!tune && !tx && !tx_calls);
    tune = tx = true; command("RX"); assert(!tune && !tx);
    const char *queries[] = {"PS","AI","IF","BY","FA","FB","FR","FT","FL","FW","ID","IS","KS","KY","MC","MD","RA","RG","RM","RT","XT","CA","AG","MR01","SM0"};
    for (unsigned i=0; i<sizeof queries/sizeof *queries; ++i) command(queries[i]);
    uint32_t random = 0x12345678;
    for (unsigned i=0; i<5000; ++i) {
        uint8_t input[33];
        for (unsigned j=0; j<sizeof input; ++j) { random = random*1664525u+1013904223u; input[j] = random>>24; }
        Kenwood_CmdParser(input, i % 34);
    }
    puts("PASS: production settings/CAT: legacy marker, ACK failure propagation, save retry, responses and RF interlocks");
}
