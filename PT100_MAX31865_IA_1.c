///////////////////////////////////////////////////////////////////////////////
//  PT100 / PT1000 + MAX31865  ->  PIC16F690 + LCD 16x2 (4 bits)
//  Firmware v2.1  -  CCS C Compiler 5.115 (PCM)  -  Simulado en Proteus 8.13
//
//  Hardware de la placa (MAX31865_PT100.pdsprj):
//    MAX31865 CS   -> RB4 (pin 13)     SCLK -> RB5 (pin 12)
//    MAX31865 SDI  <- RB6 (pin 11)     SDO  -> RB7 (pin 10)
//    MAX31865 DRDY -> RA5 (pin 2)      LED  <- RC7 (pin 9)  (ver nota)
//    LCD: RS=RC0, RW=RC1, E=RC2, D4..D7=RC3..RC6
//    RTD: 4 hilos (E+->FORCE+, S+->RTDIN+, S-->RTDIN-, E-->FORCE-)
//         RREF = R2 = 430 ohm entre BIAS/REFIN+ y REFIN-/ISENSOR
//    Reloj: oscilador interno 4 MHz (libera RA5; no requiere cristal).
//
//  IMPORTANTE (placa actual): DRDY (pin 1 del MAX31865) solo tiene R1 de
//  pull-up y NO esta ruteado al PIC. Por eso RTD_USE_DRDY=0: la espera de
//  conversion es por tiempo (peor caso del datasheet + margen). Si se agrega
//  el hilo DRDY->RA5 (pin 2), poner RTD_USE_DRDY=1 para esperar por DRDY.
//
//  Nota de alimentacion: el MAX31865 es de 3.0-3.6 V (abs. max 4.0 V). Si el
//  PIC/LCD trabajan a 5 V, alimentar el MAX31865 a 3.3 V y adaptar niveles SPI
//  (o alimentar todo a 3.3 V). Ver INFORME_MEJORAS.md.
///////////////////////////////////////////////////////////////////////////////

#include <16F690.h>
#device PASS_STRINGS=IN_RAM        // permite pasar literales de texto a lcd_text()

#fuses INTRC_IO, NOWDT, NOMCLR, PUT, BROWNOUT
#use delay(internal=4000000)          // 4 MHz, oscilador interno

//=============================================================================
//  CONFIGURACION DE USUARIO (cambiar solo esta seccion)
//=============================================================================
#define RTD_R0_OHMS         100       // PT100 = 100 ; PT1000 = 1000 (ohmios)
#define RTD_RREF_OHMS       430       // R2 de la placa (ohmios; 400/430/4000/4300)
#define RTD_WIRES           4         // 2, 3 o 4 hilos (placa actual: 4)
#define RTD_FILTER_50HZ     0         // 0 = rechazo 60 Hz ; 1 = rechazo 50 Hz
#define RTD_AUTO_MODE       0         // 0 = una conversion (1-shot) ; 1 = continuo
#define RTD_USE_DRDY        0         // 0 = espera temporizada ; 1 = usar DRDY en RA5
#define RTD_UPDATE_MS       500       // periodo de refresco de pantalla (ms)
#define RTD_SETTLE_MS       12        // VBIAS: >= 10.5*RC + 1 ms (12 ms cubre 10k/100nF)
#define RTD_FAULT_DELAY_MS  5         // ciclo manual de fallo: >= 5*RC (5 ms cubre 10k/100nF)
#define RTD_MAX_RATIO_X100  395       // umbral alto = 3.95*R0 (> 850 C = 3.9048*R0)
#define RTD_MIN_RATIO_X100  18        // umbral bajo = 0.18*R0 (< -200 C = 0.1852*R0)
#define SPI_HALF_US         2         // semiperiodo SCLK = 2 us (250 kHz; max IC 5 MHz)
//=============================================================================
//  PINES (coinciden con el esquema de Proteus)
//=============================================================================
#define MAX_CS            PIN_B4      // pin 13
#define MAX_SCLK          PIN_B5      // pin 12
#define MAX_SDI           PIN_B6      // pin 11  (PIC -> MAX31865 SDI, MOSI)
#define MAX_SDO           PIN_B7      // pin 10  (MAX31865 SDO -> PIC, MISO)
#define MAX_DRDY          PIN_A5      // pin 2   (opcional; placa actual sin ruta)
#define LED_OK            PIN_C7      // pin 9   (verde: conversion valida)
///////////////////////////////////////////////////////////////////////////////
#define LCD_RS_PIN        PIN_C0
#define LCD_RW_PIN        PIN_C1
#define LCD_ENABLE_PIN    PIN_C2
#define LCD_DATA4         PIN_C3
#define LCD_DATA5         PIN_C4
#define LCD_DATA6         PIN_C5
#define LCD_DATA7         PIN_C6
#include "LCD.C"
//=============================================================================
//  MAX31865 - MAPA COMPLETO DE REGISTROS (datasheet Rev.3, Tabla 1)
//=============================================================================
#define REG_CONFIG        0x00        // R/W  Configuracion (POR 0x00)
#define REG_RTD_MSB       0x01        // R    RTD MSB   (bits 14:7 del codigo ADC)
#define REG_RTD_LSB       0x02        // R    RTD LSB   (bits 6:0 + D0 Fault)
#define REG_HFT_MSB       0x03        // R/W  Umbral alto, MSB (POR 0xFF)
#define REG_HFT_LSB       0x04        // R/W  Umbral alto, LSB (POR 0xFF)
#define REG_LFT_MSB       0x05        // R/W  Umbral bajo, MSB (POR 0x00)
#define REG_LFT_LSB       0x06        // R/W  Umbral bajo, LSB (POR 0x00)
#define REG_FAULT         0x07        // R    Estado de fallos (POR 0x00)
#define REG_WRITE         0x80        // A7=1 escritura ; A7=0 lectura
//--- Configuracion (reg 0x00) -----------------------------------------------
#define CFG_VBIAS         0x80        // D7 1 = VBIAS conectado
#define CFG_AUTO          0x40        // D6 1 = conversion automatica continua
#define CFG_1SHOT         0x20        // D5 1 = iniciar una conversion (autoborrado)
#define CFG_3WIRE         0x10        // D4 1 = 3 hilos ; 0 = 2/4 hilos
#define CFG_FAULT_AUTO    0x04        // D3:D2 = 01 : deteccion automatica (100 us)
#define CFG_FAULT_MAN1    0x08        // D3:D2 = 10 : deteccion manual, paso 1
#define CFG_FAULT_MAN2    0x0C        // D3:D2 = 11 : deteccion manual, paso 2
#define CFG_CLEAR         0x02        // D1 1 = borrar Fault Status (autoborrado)
#define CFG_50HZ          0x01        // D0 1 = filtro 50 Hz ; 0 = filtro 60 Hz
//--- Fault Status (reg 0x07) ------------------------------------------------
#define FLT_HIGH          0x80        // D7 RTD >= umbral alto  (abierto)
#define FLT_LOW           0x40        // D6 RTD <= umbral bajo  (corto)
#define FLT_REFIN_HIGH    0x20        // D5 REFIN- > 0.85*VBIAS
#define FLT_REFIN_LOW     0x10        // D4 REFIN- < 0.85*VBIAS (FORCE- abierto)
#define FLT_RTDIN_LOW     0x08        // D3 RTDIN- < 0.85*VBIAS (FORCE- abierto)
#define FLT_OVUV          0x04        // D2 sobretension / subtension
// D1:D0 no se usan (siempre 0)
#if (RTD_WIRES == 3)
  #define RTD_WIRE_CFG    CFG_3WIRE
#else
  #define RTD_WIRE_CFG    0x00
#endif

#if (RTD_FILTER_50HZ != 0)
  #define RTD_FILT_CFG       CFG_50HZ
  #define RTD_ONESHOT_WAIT   67        // 66 ms max (50 Hz) + 1 ms
  #define RTD_AUTO_WAIT      22        // 21 ms max (50 Hz) + 1 ms
#else
  #define RTD_FILT_CFG       0x00
  #define RTD_ONESHOT_WAIT   56        // 55 ms max (60 Hz) + 1 ms
  #define RTD_AUTO_WAIT      18        // 17.6 ms max (60 Hz) + margen
#endif
#define RTD_DRDY_TIMEOUT     (RTD_ONESHOT_WAIT + 10)
//=============================================================================
//  TABLA PT100 NORMALIZADA (IEC 60751 / Callendar-Van Dusen)
//  Unidad: 0.0001*R0  (para PT100 = 0.01 ohm).  -200 C a +850 C en pasos
//  de 10 C (106 puntos).  La interpolacion lineal entre puntos de 10 C
//  tiene error maximo teorico < 0.012 C en todo el rango.
//  R(T) = R0*(1 + A*T + B*T^2 + C*(T-100)*T^3), C solo para T < 0.
//=============================================================================
const INT16 PT100_LUT[106] = {
   1852,  2283,  2710,  3134,  3554,  3972,  4388,  4800,  5211,  5619,
   6026,  6430,  6833,  7233,  7633,  8031,  8427,  8822,  9216,  9609,
  10000, 10390, 10779, 11167, 11554, 11940, 12324, 12708, 13090, 13471,
  13851, 14229, 14607, 14983, 15358, 15733, 16105, 16477, 16848, 17217,
  17586, 17953, 18319, 18684, 19047, 19410, 19771, 20131, 20490, 20848,
  21205, 21561, 21915, 22268, 22621, 22972, 23321, 23670, 24018, 24364,
  24709, 25053, 25396, 25738, 26078, 26418, 26756, 27093, 27429, 27764,
  28098, 28430, 28762, 29092, 29421, 29749, 30075, 30401, 30725, 31049,
  31371, 31692, 32012, 32330, 32648, 32964, 33279, 33593, 33906, 34218,
  34528, 34838, 35146, 35453, 35759, 36064, 36367, 36670, 36971, 37271,
  37570, 37868, 38165, 38460, 38755, 39048
};
//=============================================================================
//  SPI BIT-BANG - MAX31865 en modo SPI 1/3 (CPHA=1), CPOL=0 (SCLK reposo 0)
//  Con CPOL=0: SHIFT en flanco de subida, STROBE en flanco de bajada.
//  -> SDI se cambia antes de subir SCLK; el IC lo captura al bajar SCLK.
//  -> SDO se desplaza al subir SCLK; el PIC lo muestrea antes de bajar SCLK.
//=============================================================================
INT max_spi_byte(INT b)
{
   INT i, r;
   r = 0;
   for (i = 0; i < 8; i++)
   {
      output_bit(MAX_SDI, b & 0x80);   // MOSI valido antes del flanco de subida
      b <<= 1;
      delay_us(SPI_HALF_US);
      output_high(MAX_SCLK);           // flanco SHIFT: SDO cambia aqui
      delay_us(SPI_HALF_US);
      r <<= 1;
      if (input(MAX_SDO)) r |= 1;      // muestreo de SDO (flanco STROBE)
      output_low(MAX_SCLK);            // flanco STROBE: el IC captura SDI
      delay_us(SPI_HALF_US);
   }
   return r;
}
//--- Escritura de un registro (direccion | 0x80) -----------------------------
void max_write_reg(INT reg, INT val)
{
   output_low(MAX_CS);
   delay_us(1);                        // tCC >= 400 ns
   max_spi_byte(reg | REG_WRITE);
   max_spi_byte(val);
   delay_us(1);                        // tCCH >= 100 ns
   output_high(MAX_CS);
   delay_us(2);                        // tCWH >= 400 ns entre transacciones
}
//--- Lectura de un registro --------------------------------------------------
INT max_read_reg(INT reg)
{
   INT v;
   output_low(MAX_CS);
   delay_us(1);
   max_spi_byte(reg & 0x7F);
   v = max_spi_byte(0xFF);             // byte dummy para generar 8 relojes
   delay_us(1);
   output_high(MAX_CS);
   delay_us(2);
   return v;
}

//--- Lectura de 16 bits (auto-incremento de direccion, MSB primero) ----------
INT16 max_read16(INT reg)
{
   INT16 v;
   output_low(MAX_CS);
   delay_us(1);
   max_spi_byte(reg & 0x7F);
   v = (INT16)((INT16)max_spi_byte(0xFF) << 8);   // registro direccionado (MSB)
   v |= max_spi_byte(0xFF);                   // registro siguiente (LSB)
   delay_us(1);
   output_high(MAX_CS);
   delay_us(2);
   return v;
}
//--- Escritura de 16 bits (auto-incremento de direccion, MSB primero) --------
void max_write16(INT reg, INT16 v)
{
   output_low(MAX_CS);
   delay_us(1);
   max_spi_byte(reg | REG_WRITE);
   max_spi_byte((INT)(v >> 8));
   max_spi_byte((INT)v);
   delay_us(1);
   output_high(MAX_CS);
   delay_us(2);
}
//=============================================================================
//  INICIALIZACION: pines, umbrales (regs 0x03..0x06) y config (0x00)
//=============================================================================
void max_init(void)
{
   INT32 c;

   output_high(MAX_CS);
   output_low(MAX_SCLK);
   output_low(MAX_SDI);
   input(MAX_SDO);
#if (RTD_USE_DRDY)
   input(MAX_DRDY);
#endif
   output_low(LED_OK);
   delay_ms(5);                        // arranque del MAX31865

   // Umbral alto (0x03/0x04): codigo ADC de 15 bits + bit0 don't care.
   c = ((INT32)RTD_MAX_RATIO_X100 * 32768UL / 100UL)
       * (INT16)RTD_R0_OHMS / (INT16)RTD_RREF_OHMS;
   if (c > 32767UL) c = 32767UL;
   max_write16(REG_HFT_MSB, (INT16)(c << 1));

   // Umbral bajo (0x05/0x06).
   c = ((INT32)RTD_MIN_RATIO_X100 * 32768UL / 100UL)
       * (INT16)RTD_R0_OHMS / (INT16)RTD_RREF_OHMS;
   if (c > 32767UL) c = 32767UL;
   max_write16(REG_LFT_MSB, (INT16)(c << 1));

   // Borrar Fault Status; VBIAS segun modo.
#if (RTD_AUTO_MODE)
   max_write_reg(REG_CONFIG, CFG_VBIAS | CFG_CLEAR | RTD_WIRE_CFG | RTD_FILT_CFG);
   delay_ms(RTD_SETTLE_MS);
   max_write_reg(REG_CONFIG, CFG_VBIAS | CFG_AUTO | RTD_WIRE_CFG | RTD_FILT_CFG);
   // La primera conversion continua tarda el tiempo de una conversion 1-shot.
 #if (RTD_USE_DRDY)
   {
      INT t;
      t = RTD_DRDY_TIMEOUT;
      while (input(MAX_DRDY) && t) { delay_ms(1); t--; }
   }
 #else
   delay_ms(RTD_ONESHOT_WAIT);
 #endif
   (void)max_read16(REG_RTD_MSB);      // consume el primer resultado (DRDY->alto)
#else
   max_write_reg(REG_CONFIG, RTD_WIRE_CFG | RTD_FILT_CFG | CFG_CLEAR);
   (void)max_read16(REG_RTD_MSB);      // deja DRDY en alto si esta conectado
#endif
}
//=============================================================================
//  CICLO MANUAL DE DETECCION DE FALLOS (datasheet pag. 14)
//  Paso 1: FORCE- cerrado  -> detecta REFIN- > 0.85*VBIAS (D5)
//  Paso 2: FORCE- abierto  -> detecta REFIN-/RTDIN- < 0.85*VBIAS (D4/D3)
//  Se usa el ciclo manual porque es valido con o sin filtro de entrada;
//  conserva los bits D7/D6 ya latched durante la conversion.
//=============================================================================
void max_run_fault_cycle(INT *fault)
{
   max_write_reg(REG_CONFIG, CFG_VBIAS | RTD_WIRE_CFG | RTD_FILT_CFG | CFG_FAULT_MAN1);
   delay_ms(RTD_FAULT_DELAY_MS);
   max_write_reg(REG_CONFIG, CFG_VBIAS | RTD_WIRE_CFG | RTD_FILT_CFG | CFG_FAULT_MAN2);
   delay_ms(RTD_FAULT_DELAY_MS);
   *fault = max_read_reg(REG_FAULT) & 0xFC;
}
//=============================================================================
//  MEDICION: una conversion y lectura de RTD (regs 0x01/0x02)
//  Devuelve 1 = valido, 0 = timeout DRDY (solo si RTD_USE_DRDY=1).
//  *raw = registros RTD (bit0 = Fault).  *fault = Fault Status (0x07).
//=============================================================================
INT max_measure(INT16 *raw, INT *fault)
{
   INT ok;
#if (RTD_USE_DRDY)
   INT t;
#endif
   ok = 1;
   *fault = 0;

#if (RTD_AUTO_MODE)
   //--- Modo automatico continuo --------------------------------------------
 #if (RTD_USE_DRDY)
   t = RTD_DRDY_TIMEOUT;
   while (input(MAX_DRDY) && t) { delay_ms(1); t--; }
   ok = (INT)(t != 0);
 #else
   delay_ms(RTD_AUTO_WAIT);
 #endif
   *raw = max_read16(REG_RTD_MSB);     // completa la lectura -> DRDY alto
   if (*raw & 1)
   {
      // Salir de auto sin borrar los bits D7/D6 de esta conversion; ejecutar
      // el ciclo manual (agrega D5/D4/D3) y luego limpiar y reanudar auto.
      max_run_fault_cycle(fault);
      max_write_reg(REG_CONFIG, CFG_VBIAS | RTD_WIRE_CFG | RTD_FILT_CFG | CFG_CLEAR);
      max_write_reg(REG_CONFIG, CFG_VBIAS | CFG_AUTO | RTD_WIRE_CFG | RTD_FILT_CFG);
 #if (!RTD_USE_DRDY)
      delay_ms(RTD_ONESHOT_WAIT);      // primera conversion tras reanudar auto
 #endif
   }
   return ok;

#else
   //--- Modo 1-shot (normalmente apagado) ----------------------------------
   // 1) VBIAS on + borrar fallos latched; esperar asentamiento de VBIAS/filtro.
   max_write_reg(REG_CONFIG, CFG_VBIAS | RTD_WIRE_CFG | RTD_FILT_CFG | CFG_CLEAR);
   delay_ms(RTD_SETTLE_MS);
   // 2) Lanzar una conversion: se dispara cuando CS sube tras el 1-shot.
   max_write_reg(REG_CONFIG, CFG_VBIAS | CFG_1SHOT | RTD_WIRE_CFG | RTD_FILT_CFG);
   // 3) Esperar resultado (DRDY o peor caso del datasheet + margen).
 #if (RTD_USE_DRDY)
   t = RTD_DRDY_TIMEOUT;
   while (input(MAX_DRDY) && t) { delay_ms(1); t--; }
   ok = (INT)(t != 0);
 #else
   delay_ms(RTD_ONESHOT_WAIT);
 #endif
   // 4) Lectura de 0x01 y 0x02 en una sola trama: DRDY vuelve a alto.
   *raw = max_read16(REG_RTD_MSB);
   if (*raw & 1)
   {
      // 5) Ciclo manual de deteccion; conserva D7/D6 de esta conversion.
      max_run_fault_cycle(fault);
      // 6) VBIAS off + borrar fallos latched (D5/D3/D2 = 0).
      max_write_reg(REG_CONFIG, RTD_WIRE_CFG | RTD_FILT_CFG | CFG_CLEAR);
   }
   else
   {
      // 6) VBIAS off entre conversiones (bajo consumo).
      max_write_reg(REG_CONFIG, RTD_WIRE_CFG | RTD_FILT_CFG);
   }
   return ok;
#endif
}

//=============================================================================
//  CONVERSION ADC -> TEMPERATURA (punto fijo, sin float)
//  R = codigo * RREF / 2^15 ;  rn = R/R0 * 10000  (unidad 0.01 ohm PT100)
//=============================================================================
INT16 max_raw_to_rn(INT16 raw)
{
   INT16 code;
   INT32 rc;
   INT16 rn;

   code = raw >> 1;                    // descarta el bit Fault (D0)
   // R en centiohmios: (code * RREF * 100 / 32768) = (code*RREF*25)/8192
   rc = ((INT32)code * (INT16)RTD_RREF_OHMS * 25UL + 4096UL) >> 13;
   // Normalizar a R/R0*10000 para usar una sola tabla PT100 con PT100/PT1000.
   rn = (INT16)((rc * 100UL + (INT16)(RTD_R0_OHMS / 2)) / (INT16)RTD_R0_OHMS);
   return rn;
}
///////////////////////////////////////////////////////////////////////////////
SIGNED INT32 max_rn_to_temp(INT16 rn)
{
   INT16 lo, hi, mid, span;
   INT32 rem;
   SIGNED INT32 t;

   if (rn <= PT100_LUT[0])   return -20000L;    // -200.00 C
   if (rn >= PT100_LUT[105]) return  85000L;    // +850.00 C

   lo = 0;
   hi = 105;
   while ((INT16)(hi - lo) > 1)
   {
      mid = (INT16)((lo + hi) >> 1);
      if (rn >= PT100_LUT[mid]) lo = mid; else hi = mid;
   }
   span = PT100_LUT[lo + 1] - PT100_LUT[lo];
   t = (SIGNED INT32)lo * 1000L - 20000L;                 // temperatura del punto base
   rem = ((INT32)(rn - PT100_LUT[lo]) * 1000UL + (INT16)(span >> 1)) / span;
   return t + (SIGNED INT32)rem;                           // centi-grados C
}
//=============================================================================
//  VISUALIZACION LCD 16x2 (sin printf ni punto flotante)
//=============================================================================
void lcd_text(char *s)
{
   while (*s) { lcd_putc(*s); s++; }
}
///////////////////////////////////////////////////////////////////////////////
void lcd_hex(INT v)
{
   INT n;
   n = v >> 4;
   lcd_putc((n < 10) ? (char)('0' + n) : (char)('A' + n - 10));
   n = v & 0x0F;
   lcd_putc((n < 10) ? (char)('0' + n) : (char)('A' + n - 10));
}
// Linea 1: "T= 110.00 C OK  " (campo de 7 caracteres alineado a la derecha)
//          "T=  -0.03 C OK  " / "T= -50.00 C OK  " / "T=-200.00 C OK  "
void show_temperature(SIGNED INT32 t)
{
   INT16 v, w;
   INT frac;
   char s;

   lcd_gotoxy(1, 1);
   lcd_putc('T'); lcd_putc('=');
   if (t < 0) { s = '-'; v = (INT16)(-t); }
   else       { s = ' '; v = (INT16)t;  }

   w = v / 100;
   frac = (INT)(v - w * 100);
   if (w >= 100)
   {
      lcd_putc(s);
      lcd_putc((char)('0' + (w / 100) % 10));
   }
   else
   {
      lcd_putc(' ');
      if (w >= 10) lcd_putc(s);
      else { lcd_putc(' '); lcd_putc(s); }
   }
   if (w >= 10) lcd_putc((char)('0' + (w / 10) % 10));
   lcd_putc((char)('0' + (w % 10)));
   lcd_putc('.');
   lcd_putc((char)('0' + (frac / 10)));
   lcd_putc((char)('0' + (frac % 10)));
   lcd_text(" C OK  ");
}
///////////////////////////////////////////////////////////////////////////////
void show_resistance(INT32 rc)
{
   INT16 whole, frac;

   whole = (INT16)(rc / 100UL);           // ohmios enteros (<= 4295)
   frac = (INT16)(rc - (INT32)whole * 100UL);
   lcd_gotoxy(1, 2);
   lcd_putc('R'); lcd_putc('=');
   lcd_putc((whole >= 1000) ? (char)('0' + (whole / 1000) % 10) : ' ');
   lcd_putc((whole >= 100)  ? (char)('0' + (whole / 100) % 10)  : ' ');
   lcd_putc((whole >= 10)   ? (char)('0' + (whole / 10) % 10)   : ' ');
   lcd_putc((char)('0' + (whole % 10)));
   lcd_putc('.');
   lcd_putc((char)('0' + (frac / 10)));
   lcd_putc((char)('0' + (frac % 10)));
   lcd_text(" ohm   ");
}
///////////////////////////////////////////////////////////////////////////////
void show_fault(INT fs)
{
   lcd_gotoxy(1, 2);
   lcd_putc('F'); lcd_putc('=');
   lcd_hex(fs);
   lcd_putc(' ');
   if (fs & FLT_HIGH)            lcd_text("RTD ABIERTO");  // 11 -> 16
   else if (fs & FLT_LOW)        lcd_text("RTD CORTO  ");
   else if (fs & FLT_REFIN_HIGH) lcd_text("REFIN- ALTO");
   else if (fs & FLT_REFIN_LOW)  lcd_text("REFIN- BAJO");
   else if (fs & FLT_RTDIN_LOW)  lcd_text("RTDIN- BAJO");
   else if (fs & FLT_OVUV)       lcd_text("OV/UV      ");
   else                          lcd_text("SIN DATO   ");
}
//=============================================================================
//  PRINCIPAL
//=============================================================================
void main(void)
{
   INT16 raw, rn;
   INT fs, ok;
   INT32 rc;
   SIGNED INT32 t;

   setup_oscillator(OSC_4MHZ);         // oscilador interno a 4 MHz
   lcd_init();
   max_init();

   // Cartel de inicio: " MAX31865 PT100 " / "  Iniciando...  "
   lcd_gotoxy(1, 1);
   lcd_text(" MAX31865 PT100 ");
   lcd_gotoxy(1, 2);
   lcd_text("  Iniciando...  ");
   delay_ms(500);
   ////////////////////////////////////////////////////////////////////////////
   while (TRUE)
   {
      ok = max_measure(&raw, &fs);

      if (!ok)
      {
         output_low(LED_OK);
         // "SIN CONVERSION  " / "TIMEOUT DRDY    "
         lcd_gotoxy(1, 1);
         lcd_text("SIN CONVERSION  ");
         lcd_gotoxy(1, 2);
         lcd_text("TIMEOUT DRDY    ");
      }
      else if (raw & 1)
      {
         output_low(LED_OK);
         // "MAX31865 FALLO  " / "F=xx ..."
         lcd_gotoxy(1, 1);
         lcd_text("MAX31865 FALLO  ");
         show_fault(fs);
      }
      else
      {
         output_high(LED_OK);
         rn = max_raw_to_rn(raw);
         t  = max_rn_to_temp(rn);
         rc = ((INT32)rn * (INT16)RTD_R0_OHMS + 50UL) / 100UL;   // centiohmios
         show_temperature(t);
         show_resistance(rc);
      }

      delay_ms(RTD_UPDATE_MS);
   }
}
