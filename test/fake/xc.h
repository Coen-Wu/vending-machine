/*
 * xc.h（假的）- 讓韌體模組可以在電腦上編譯、測試
 *
 * 編譯測試時用這個檔案代替 XC8 的 <xc.h>，暫存器只是普通變數（定義在 fake_regs.c）。
 * 除了資料 EEPROM，沒有模擬硬體行為：中斷不會自己發生，要由測試程式呼叫 xxx_isr()。
 * 只列出目前測試用到的暫存器；編譯時說找不到某個暫存器，就照同樣格式補上。
 *
 * 注意：電腦的 int 是 32 位元，PIC 是 16 位元，所以 int 溢位的錯誤在這裡測不出來。
 */
#ifndef FAKE_XC_H
#define FAKE_XC_H

/* 跟真的暫存器一樣，整個位元組和個別位元是同一塊記憶體。位元由低到高排列 */
#define FAKE_REG(name, b0, b1, b2, b3, b4, b5, b6, b7)                  \
    typedef union {                                                     \
        unsigned char byte;                                             \
        struct {                                                        \
            unsigned char b0:1; unsigned char b1:1;                     \
            unsigned char b2:1; unsigned char b3:1;                     \
            unsigned char b4:1; unsigned char b5:1;                     \
            unsigned char b6:1; unsigned char b7:1;                     \
        } bits;                                                         \
    } fake_##name##_t;                                                  \
    extern volatile fake_##name##_t fake_##name

FAKE_REG(PORTA, RA0, RA1, RA2, RA3, RA4, RA5, RA6, RA7);
FAKE_REG(PORTB, RB0, RB1, RB2, RB3, RB4, RB5, RB6, RB7);
FAKE_REG(TRISA, TRISA0, TRISA1, TRISA2, TRISA3, TRISA4, TRISA5, TRISA6, TRISA7);
FAKE_REG(TRISB, TRISB0, TRISB1, TRISB2, TRISB3, TRISB4, TRISB5, TRISB6, TRISB7);
FAKE_REG(TRISC, TRISC0, TRISC1, TRISC2, TRISC3, TRISC4, TRISC5, TRISC6, TRISC7);
FAKE_REG(TRISD, TRISD0, TRISD1, TRISD2, TRISD3, TRISD4, TRISD5, TRISD6, TRISD7);
FAKE_REG(LATA, LATA0, LATA1, LATA2, LATA3, LATA4, LATA5, LATA6, LATA7);
FAKE_REG(LATC, LATC0, LATC1, LATC2, LATC3, LATC4, LATC5, LATC6, LATC7);
FAKE_REG(LATD, LATD0, LATD1, LATD2, LATD3, LATD4, LATD5, LATD6, LATD7);
FAKE_REG(INTCON, RBIF, INT0IF, TMR0IF, RBIE, INT0IE, TMR0IE, GIEL, GIEH);
FAKE_REG(INTCON2, RBIP, INTCON2_1, TMR0IP, INTCON2_3, INTEDG2, INTEDG1, INTEDG0, RBPU);
FAKE_REG(PIR1, TMR1IF, TMR2IF, CCP1IF, SSPIF, TXIF, RCIF, ADIF, PSPIF);
FAKE_REG(PIE1, TMR1IE, TMR2IE, CCP1IE, SSPIE, TXIE, RCIE, ADIE, PSPIE);
FAKE_REG(IPR1, TMR1IP, TMR2IP, CCP1IP, SSPIP, TXIP, RCIP, ADIP, PSPIP);
FAKE_REG(T0CON, T0PS0, T0PS1, T0PS2, PSA, T0SE, T0CS, T08BIT, TMR0ON);
FAKE_REG(T1CON, TMR1ON, TMR1CS, T1SYNC, T1OSCEN, T1CKPS0, T1CKPS1, T1RUN, RD16);
FAKE_REG(EECON1, RD, WR, WREN, WRERR, FREE, EECON1_5, CFGS, EEPGD);
FAKE_REG(TXSTA, TX9D, TRMT, BRGH, SENDB, SYNC, TXEN, TX9, CSRC);
FAKE_REG(RCSTA, RX9D, OERR, FERR, ADDEN, CREN, SREN, RX9, SPEN);
FAKE_REG(BAUDCON, ABDEN, WUE, BAUDCON_2, BRG16, TXCKP, RXDTP, RCIDL, ABDOVF);

#define TXSTAbits   fake_TXSTA.bits
#define RCSTAbits   fake_RCSTA.bits
#define BAUDCONbits fake_BAUDCON.bits
#define TRISCbits   fake_TRISC.bits
#define PORTAbits   fake_PORTA.bits
#define PORTBbits   fake_PORTB.bits
#define TRISA       fake_TRISA.byte
#define TRISAbits   fake_TRISA.bits
#define TRISBbits   fake_TRISB.bits
#define TRISC       fake_TRISC.byte
#define TRISD       fake_TRISD.byte
#define LATA        fake_LATA.byte
#define LATAbits    fake_LATA.bits
#define LATC        fake_LATC.byte
#define LATCbits    fake_LATC.bits
#define LATD        fake_LATD.byte
#define LATDbits    fake_LATD.bits
#define INTCONbits  fake_INTCON.bits
#define GIE         GIEH    /* 同一個位元的兩個名字 */
#define INTCON2bits fake_INTCON2.bits
#define PIR1bits    fake_PIR1.bits
#define PIE1bits    fake_PIE1.bits
#define IPR1bits    fake_IPR1.bits
#define T0CON       fake_T0CON.byte
#define T0CONbits   fake_T0CON.bits
#define T1CON       fake_T1CON.byte
#define T1CONbits   fake_T1CON.bits

extern volatile unsigned char TMR0L, TMR1H, TMR1L;
extern volatile unsigned char SPBRG, SPBRGH, TXREG, RCREG;

/*
 * 資料 EEPROM：每次存取 EECON1、EEDATA 時先完成 RD / WR 要求的動作。
 * 沒開 WREN 或解鎖順序不對就不會寫入，跟真的一樣。
 */
extern unsigned char fake_eeprom[256];
extern volatile unsigned char EEADR;
volatile fake_EECON1_t *fake_eecon1(void);
volatile unsigned char *fake_eecon2(void);
volatile unsigned char *fake_eedata(void);
#define EECON1bits  (fake_eecon1()->bits)
#define EECON2      (*fake_eecon2())
#define EEDATA      (*fake_eedata())

/* 延遲不會真的等，改成呼叫這個函式；用到延遲的測試要自己定義它（見 test_lcd.c） */
void fake_delay_us(unsigned long us);
#define __delay_us(x) fake_delay_us(x)
#define __delay_ms(x) fake_delay_us((x) * 1000UL)

#endif
