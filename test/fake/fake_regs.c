/* fake_regs.c - 假暫存器的實體，每個測試程式都會連結這個檔案 */
#include <xc.h>

volatile fake_PORTA_t   fake_PORTA;
volatile fake_PORTB_t   fake_PORTB;
volatile fake_TRISA_t   fake_TRISA;
volatile fake_TRISB_t   fake_TRISB;
volatile fake_TRISC_t   fake_TRISC;
volatile fake_TRISD_t   fake_TRISD;
volatile fake_LATA_t    fake_LATA;
volatile fake_LATC_t    fake_LATC;
volatile fake_LATD_t    fake_LATD;
volatile fake_INTCON_t  fake_INTCON;
volatile fake_INTCON2_t fake_INTCON2;
volatile fake_PIR1_t    fake_PIR1;
volatile fake_PIE1_t    fake_PIE1;
volatile fake_IPR1_t    fake_IPR1;
volatile fake_T0CON_t   fake_T0CON;
volatile fake_T1CON_t   fake_T1CON;
volatile fake_TXSTA_t   fake_TXSTA;
volatile fake_RCSTA_t   fake_RCSTA;
volatile fake_BAUDCON_t fake_BAUDCON;

volatile unsigned char TMR0L, TMR1H, TMR1L;
volatile unsigned char SPBRG, SPBRGH, TXREG, RCREG;

/* ---- 資料 EEPROM ---- */
unsigned char fake_eeprom[256];
volatile unsigned char EEADR;
static volatile fake_EECON1_t eecon1;
static volatile unsigned char eedata;
static volatile unsigned char eecon2[2];    /* 最近兩次寫入 EECON2 的值，[1] 較新 */

static void run_eeprom(void)
{
    if (eecon1.bits.RD) {
        eedata = fake_eeprom[EEADR];
        eecon1.bits.RD = 0;
    }
    if (eecon1.bits.WR) {
        if (eecon1.bits.WREN && eecon2[0] == 0x55 && eecon2[1] == 0xAA) fake_eeprom[EEADR] = eedata;
        eecon1.bits.WR = 0;
        eecon2[0] = eecon2[1] = 0;
    }
}

volatile fake_EECON1_t *fake_eecon1(void) { run_eeprom(); return &eecon1; }
volatile unsigned char *fake_eedata(void) { run_eeprom(); return &eedata; }
volatile unsigned char *fake_eecon2(void) { eecon2[0] = eecon2[1]; return &eecon2[1]; }
