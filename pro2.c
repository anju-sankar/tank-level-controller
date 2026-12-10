#include <xc.h>

#define _XTAL_FREQ 20000000

// Configuration bits
#pragma config FOSC = HS
#pragma config WDTE = OFF
#pragma config PWRTE = ON
#pragma config BOREN = ON
#pragma config LVP = OFF
#pragma config CPD = OFF
#pragma config WRT = OFF
#pragma config CP = OFF

// LCD connections (4-bit mode: D4-D7 on RC2-RC5)
#define RS RC0
#define EN RC1

// L293D motor driver connections
#define MOTOR_IN1 RD0
#define MOTOR_IN2 RD1
#define MOTOR_EN1 RD2

// Alarm output connection
#define ALARM_LED RC7
#define BUZZER    RD3

// Input connections
#define MANUAL_SWITCH  RB0
#define DRY_RUN_SWITCH RB1

// Water level thresholds
#define PUMP_START_LEVEL 30
#define PUMP_STOP_LEVEL  40
#define OVERFLOW_LEVEL   45

// Pump state
unsigned char pumpState = 0;

// ADC function (AN0 / RA0)
unsigned int ADC_Read(void)
{
    __delay_us(20); // Acquisition delay for ADC sampling capacitor
    GO_nDONE = 1;
    while (GO_nDONE);
    return ((ADRESH << 8) | ADRESL);
}

// Pulse LCD Enable pin
void LCD_Pulse_Enable(void)
{
    EN = 1;
    __delay_us(2);
    EN = 0;
    __delay_us(100);
}

// Write upper 4 bits (bits 7..4) of nibble to RC5..RC2 (D7..D4)
// Preserves RC7..RC6 and RC1..RC0
void LCD_Write_Nibble(unsigned char nibble)
{
    unsigned char bits = (nibble >> 2) & 0x3C; // Map bits 7..4 into bit positions 5..2
    PORTC = (PORTC & ~0x3C) | bits;
    LCD_Pulse_Enable();
}

// Send byte (command or data) as two 4-bit nibbles
void LCD_Send_Byte(unsigned char val, unsigned char isData)
{
    RS = isData ? 1 : 0;
    LCD_Write_Nibble(val & 0xF0);        // High nibble first
    LCD_Write_Nibble((val << 4) & 0xF0); // Low nibble second

    if (val == 0x01 || val == 0x02)
    {
        __delay_ms(2); // Clear display / Return home need longer delay
    }
    else
    {
        __delay_us(50);
    }
}

// LCD command
void LCD_Command(unsigned char cmd)
{
    LCD_Send_Byte(cmd, 0);
}

// LCD data
void LCD_Data(unsigned char data)
{
    LCD_Send_Byte(data, 1);
}

// LCD 4-bit initialization
void LCD_Init(void)
{
    TRISC &= ~0x3F; // RC0-RC5 as outputs (RS, EN, D4-D7)

    RS = 0;
    EN = 0;
    PORTC &= ~0x3F;

    __delay_ms(20); // Wait >15ms after power-up

    // HD44780 4-bit entry sequence (send high nibbles)
    LCD_Write_Nibble(0x30);
    __delay_ms(5);
    LCD_Write_Nibble(0x30);
    __delay_us(150);
    LCD_Write_Nibble(0x30);
    __delay_us(150);
    LCD_Write_Nibble(0x20); // Switch to 4-bit interface
    __delay_us(150);

    // Now send full bytes in 4-bit mode
    LCD_Command(0x28); // 4-bit mode, 2 lines, 5x8 dots
    LCD_Command(0x0C); // Display ON, cursor OFF, blink OFF
    LCD_Command(0x06); // Entry mode: increment cursor, no shift
    LCD_Command(0x01); // Clear display
}

// Display string
void LCD_String(const char *str)
{
    while (*str)
    {
        LCD_Data(*str++);
    }
}

// Display 3-digit number (0-999)
void LCD_Number(unsigned int num)
{
    if (num > 999)
    {
        num = 999;
    }
    LCD_Data((num / 100) + '0');
    LCD_Data(((num / 10) % 10) + '0');
    LCD_Data((num % 10) + '0');
}

// Pump control logic via L293D (RD0=IN1, RD1=IN2, RD2=EN1)
void Pump_Control(unsigned char level,
                  unsigned char dryRun,
                  unsigned char manualMode)
{
    // Manual maintenance mode
    if (manualMode)
    {
        pumpState = 0;
    }
    // Dry-run protection
    else if (dryRun)
    {
        pumpState = 0;
    }
    // Overflow protection
    else if (level >= OVERFLOW_LEVEL)
    {
        pumpState = 0;
    }
    // Hysteresis control
    else
    {
        if (level <= PUMP_START_LEVEL)
        {
            pumpState = 1;
        }
        else if (level >= PUMP_STOP_LEVEL)
        {
            pumpState = 0;
        }
    }

    if (pumpState)
    {
        MOTOR_IN1 = 1;
        MOTOR_IN2 = 0;
        MOTOR_EN1 = 1;
    }
    else
    {
        MOTOR_IN1 = 0;
        MOTOR_IN2 = 0;
        MOTOR_EN1 = 0;
    }
}

void main(void)
{
    unsigned int adcValue;
    unsigned char waterLevel;
    unsigned char dryRun;
    unsigned char manualMode;

    // Port direction configuration
    TRISA0 = 1;     // RA0/AN0 analog input
    TRISC  = 0x00;  // RC0-RC7 outputs (LCD & alarm)
    TRISD &= ~0x0F; // RD0 (IN1), RD1 (IN2), RD2 (EN1),rD3-BUZZER as outputs
    TRISB0 = 1;     // Manual switch input
    TRISB1 = 1;     // Dry-run switch input

    // Initialize outputs
    PORTC = 0x00;
    PORTD &= ~0x07;

    // Right-justified result, AN0 analog, others digital
    ADCON1 = 0x8E;

    // ADC clock Fosc/32 (suitable for 20 MHz), channel AN0, ADC ON
    ADCON0 = 0x81;

    LCD_Init();

    LCD_Command(0x80);
    LCD_String("TANK CONTROLLER"); 
    

    __delay_ms(1500);

    LCD_Command(0x01);

    while (1)
    {
        // Read analog level sensor and convert to 0-100%
        adcValue = ADC_Read();
        waterLevel = (unsigned char)((adcValue * 100UL) / 1023UL);

        // Read active-low digital switches
        manualMode = (MANUAL_SWITCH == 0);
        dryRun = (DRY_RUN_SWITCH == 0);

        // Execute pump control
        Pump_Control(waterLevel, dryRun, manualMode);

        // Update alarm LED and buzzer (both driven by RC7)
        if (dryRun || waterLevel >= OVERFLOW_LEVEL)
        {
            ALARM_LED = 1;
            BUZZER = 1;
        }
        else
        {
            ALARM_LED = 0;
            BUZZER = 0;
        }

        // LCD first row
        LCD_Command(0x80);
        LCD_String("LEVEL: ");
        LCD_Number(waterLevel);
        LCD_Data('%');
        LCD_String("   ");

        // LCD second row
        LCD_Command(0xC0);

        if (manualMode)
        {
            LCD_String("MANUAL MODE     ");
        }
        else if (dryRun)
        {
            LCD_String("DRY RUN ALARM   ");
        }
        else if (waterLevel >= OVERFLOW_LEVEL)
        {
            LCD_String("OVERFLOW ALARM  ");
        }
        else if (pumpState)
        {
            LCD_String("PUMP: ON        ");
        }
        else
        {
            LCD_String("PUMP: OFF       ");
        }

        __delay_ms(300);
    }
}