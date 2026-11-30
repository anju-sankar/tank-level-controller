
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

// LCD connections
#define RS RC0
#define EN RC1

// Output connections
#define PUMP_RELAY RC2
#define ALARM_LED RC3
#define BUZZER RC4

// Input connections
#define MANUAL_SWITCH RB0
#define DRY_RUN_SWITCH RB1

// Water level thresholds
#define PUMP_START_LEVEL 30
#define PUMP_STOP_LEVEL 80
#define OVERFLOW_LEVEL 95

// Pump state
unsigned char pumpState = 0;

// ADC function
unsigned int ADC_Read()
{
    GO_nDONE = 1;

    while(GO_nDONE);

    return ((ADRESH << 8) | ADRESL);
}

// LCD command
void LCD_Command(unsigned char cmd)
{
    RS = 0;
    PORTD = cmd;

    EN = 1;
    __delay_ms(2);
    EN = 0;

    __delay_ms(2);
}

// LCD data
void LCD_Data(unsigned char data)
{
    RS = 1;
    PORTD = data;

    EN = 1;
    __delay_ms(2);
    EN = 0;

    __delay_ms(2);
}

// LCD initialization
void LCD_Init()
{
    TRISD = 0x00;

    TRISC0 = 0;
    TRISC1 = 0;

    __delay_ms(20);

    LCD_Command(0x38);
    LCD_Command(0x0C);
    LCD_Command(0x06);
    LCD_Command(0x01);
}

// Display string
void LCD_String(const char *str)
{
    while(*str)
    {
        LCD_Data(*str++);
    }
}

// Display number
void LCD_Number(unsigned int num)
{
    LCD_Data((num / 100) + '0');
    LCD_Data(((num / 10) % 10) + '0');
    LCD_Data((num % 10) + '0');
}

// Pump control logic
void Pump_Control(unsigned char level,
                  unsigned char dryRun,
                  unsigned char manualMode)
{
    // Manual maintenance mode
    if(manualMode)
    {
        pumpState = 0;
    }

    // Dry-run protection
    else if(dryRun)
    {
        pumpState = 0;
    }

    // Overflow protection
    else if(level >= OVERFLOW_LEVEL)
    {
        pumpState = 0;
    }

    // Hysteresis control
    else
    {
        if(level <= PUMP_START_LEVEL)
        {
            pumpState = 1;
        }

        else if(level >= PUMP_STOP_LEVEL)
        {
            pumpState = 0;
        }
    }

    PUMP_RELAY = pumpState;
}

// Main program
void main()
{
    unsigned int adcValue;
    unsigned char waterLevel;
    unsigned char dryRun;
    unsigned char manualMode;

    // Port configuration
    TRISA0 = 1;

    TRISC = 0x00;
    TRISD = 0x00;

    TRISB0 = 1;
    TRISB1 = 1;

    // Initialize outputs
    PORTC = 0x00;
    PORTD = 0x00;

    // Disable analog inputs except AN0
    ADCON1 = 0x8E;

    // ADC: Fosc/32, channel AN0, ADC enabled
    ADCON0 = 0x81;

    LCD_Init();

    LCD_Command(0x80);
    LCD_String("TANK CONTROLLER");

    __delay_ms(1500);

    LCD_Command(0x01);

    while(1)
    {
        // Read analog level sensor
        adcValue = ADC_Read();

        // Convert ADC reading to percentage
        waterLevel = (adcValue * 100UL) / 1023;

        // Read digital switches
        manualMode = (MANUAL_SWITCH == 0);
        dryRun = (DRY_RUN_SWITCH == 0);

        // Execute pump control
        Pump_Control(waterLevel, dryRun, manualMode);

        // Update alarm
        if(dryRun || waterLevel >= OVERFLOW_LEVEL)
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

        if(manualMode)
        {
            LCD_String("MANUAL MODE     ");
        }
        else if(dryRun)
        {
            LCD_String("DRY RUN ALARM   ");
        }
        else if(waterLevel >= OVERFLOW_LEVEL)
        {
            LCD_String("OVERFLOW ALARM  ");
        }
        else if(pumpState)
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
