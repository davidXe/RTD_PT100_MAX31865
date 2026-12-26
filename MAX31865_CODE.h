///////////////////////////////////////////////////////////////////////////////
//  MAX31865_CODE.h
//  Libreria SPI generica para el MAX31865 (RTD PT100 / PT1000)
//  CCS C Compiler V5.115 (PCM/PCH/PCD) - sin float, sin malloc
//
//  QUE ES:
//    Libreria reutilizable entre proyectos y microcontroladores (PIC).
//    Todo el acceso al MAX31865 (registros, SPI bit-bang, modos, fallos,
//    umbrales y conversion a temperatura) esta aqui. La aplicacion solo
//    define los pines del PIC y usa la API max_*().
//
//  COMO USARLA (CCS C):
//    En UN solo archivo .c del proyecto (normalmente main.c):
//
//        #include <16F690.h>          // o el PIC que corresponda
//        #use delay(internal=4000000)
//
//        // --- pines y opciones de placa (antes de incluir la libreria) ---
//        #define MAX31865_CS_PIN     PIN_B4
//        #define MAX31865_SCLK_PIN   PIN_B5
//        #define MAX31865_SDI_PIN    PIN_B6
//        #define MAX31865_SDO_PIN    PIN_B7
//        #define MAX31865_USE_DRDY   0        // 1 si DRDY esta conectado al PIC
//        #define MAX31865_DRDY_PIN   PIN_A5   // solo se compila si USE_DRDY=1
//
//        #define MAX31865_CODE_IMPLEMENTATION
//        #include "MAX31865_CODE.h"   // define el codigo de la libreria
//
//    En otros .c del mismo proyecto que solo llamen a la libreria:
//
//        #include "MAX31865_CODE.h"   // sin MAX31865_CODE_IMPLEMENTATION
//
//    Si se redefinen pines/valores ANTES del #include, esos valores se usan.
//    Si no se definen, se usan los valores por defecto (placa Proteus PT100
//    con PIC16F690: CS=RB4, SCLK=RB5, SDI=RB6, SDO=RB7, DRDY=RA5).
//
//  POSIBILIDADES DEL MAX31865 QUE CUBRE LA LIBRERIA:
//    - Acceso SPI bit-bang en modo SPI 1/3 (CPOL=0, CPHA=1), hasta 5 MHz.
//    - Mapa completo de registros: Config (0x00), RTD MSB/LSB (0x01/0x02),
//      Umbral alto (0x03/0x04), Umbral bajo (0x05/0x06), Fallo (0x07).
//    - Lectura/escritura de 8 y 16 bits con auto-incremento de direccion.
//    - 2, 3 o 4 hilos (bit 3WIRE), seleccionable en tiempo de ejecucion.
//    - Filtro 50 Hz / 60 Hz, seleccionable en tiempo de ejecucion.
//    - Conversion 1-shot (normalmente apagado) o continua (AUTO).
//    - VBIAS controlable, 1-shot, borrado de fallos latchados.
//    - Espera por tiempo (peor caso datasheet) o por pin DRDY activo-bajo.
//    - Umbrales de fallo alto/bajo (codigo ADC 15 bits o razon R/R0 x100).
//    - Ciclo manual de deteccion de fallos (paso 1 y paso 2) y bits D3:D2
//      de deteccion automatica / manual accesibles via configuracion.
//    - Estado completo de fallos: RTD alto/bajo, REFIN- alto/bajo,
//      RTDIN- bajo, sobretension/subtension.
//    - Conversion a resistencia (centiohmios) y temperatura (centi-grados C)
//      con tabla IEC 60751 / Callendar-Van Dusen, sin punto flotante.
//    - PT100, PT1000 o cualquier R0/RREF mediante configuracion en runtime.
//
//  NOTA DE TIPOS (CCS PCM, PIC16):
//    unsigned int8  -> 1 byte
//    unsigned int16 -> 2 bytes sin signo (rn y LUT llegan a 39048)
//    signed int32   -> 4 bytes con signo (temperatura en centi-grados)
//    int16          -> 2 bytes con signo (R0/RREF en ohmios)
///////////////////////////////////////////////////////////////////////////////

#ifndef MAX31865_CODE_H
#define MAX31865_CODE_H

//=============================================================================
//  CONFIGURACION DE PINES / VALORES POR DEFECTO
//  (redefinir en el .c de la aplicacion ANTES de #include "MAX31865_CODE.h")
//=============================================================================
#ifndef MAX31865_CS_PIN
#define MAX31865_CS_PIN            PIN_B4
#endif
#ifndef MAX31865_SCLK_PIN
#define MAX31865_SCLK_PIN          PIN_B5
#endif
#ifndef MAX31865_SDI_PIN
#define MAX31865_SDI_PIN           PIN_B6
#endif
#ifndef MAX31865_SDO_PIN
#define MAX31865_SDO_PIN           PIN_B7
#endif
// DRDY: activo bajo. Solo se usa si MAX31865_USE_DRDY == 1.
#ifndef MAX31865_USE_DRDY
#define MAX31865_USE_DRDY          0
#endif
#ifndef MAX31865_DRDY_PIN
#define MAX31865_DRDY_PIN          PIN_A5
#endif

// Semi-periodo SCLK en us (2 us = 250 kHz; max datasheet = 5 MHz)
#ifndef MAX31865_SPI_HALF_US
#define MAX31865_SPI_HALF_US       2
#endif

// Sensor y RREF de la placa
#ifndef MAX31865_R0_OHMS
#define MAX31865_R0_OHMS           100    // PT100=100 ; PT1000=1000
#endif
#ifndef MAX31865_RREF_OHMS
#define MAX31865_RREF_OHMS         430    // R2 de la placa (400/430/4000/4300)
#endif
#ifndef MAX31865_DEFAULT_WIRES
#define MAX31865_DEFAULT_WIRES     4      // 2, 3 o 4 hilos
#endif
#ifndef MAX31865_DEFAULT_FILTER_50HZ
#define MAX31865_DEFAULT_FILTER_50HZ  0   // 0=60 Hz ; 1=50 Hz
#endif
#ifndef MAX31865_DEFAULT_AUTO_MODE
#define MAX31865_DEFAULT_AUTO_MODE    0   // 0=1-shot ; 1=continuo
#endif
#ifndef MAX31865_DEFAULT_USE_DRDY
#define MAX31865_DEFAULT_USE_DRDY     0   // 0=espera temporizada ; 1=DRDY
#endif

// Tiempos de espera (datasheet Rev.3)
#ifndef MAX31865_SETTLE_MS
#define MAX31865_SETTLE_MS         12     // VBIAS: >= 10.5*RC + 1 ms
#endif
#ifndef MAX31865_FAULT_DELAY_MS
#define MAX31865_FAULT_DELAY_MS    5      // ciclo manual: >= 5*RC
#endif

// Umbrales de fallo expresados como R/R0 * 100
#ifndef MAX31865_HIGH_RATIO_X100
#define MAX31865_HIGH_RATIO_X100   395    // 3.95*R0 (> 850 C = 3.9048*R0)
#endif
#ifndef MAX31865_LOW_RATIO_X100
#define MAX31865_LOW_RATIO_X100    18     // 0.18*R0 (< -200 C = 0.1852*R0)
#endif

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
#define REG_ADDR_MASK     0x7F        // A6:A0 direccion de registro

//--- Configuracion (reg 0x00) -----------------------------------------------
#define CFG_VBIAS         0x80        // D7 1 = VBIAS conectado
#define CFG_AUTO          0x40        // D6 1 = conversion automatica continua
#define CFG_1SHOT         0x20        // D5 1 = iniciar una conversion (autoborrado)
#define CFG_3WIRE         0x10        // D4 1 = 3 hilos ; 0 = 2/4 hilos
#define CFG_FAULT_NONE    0x00        // D3:D2 = 00 : sin deteccion de fallos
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
#define FLT_MASK          0xFC        // D1:D0 no se usan (siempre 0)

//=============================================================================
//  ESTADO DE CONFIGURACION EN TIEMPO DE EJECUCION
//  (los valores iniciales son los macros de arriba)
//=============================================================================
extern int16         max_r0_ohms;       // R0 del sensor (ohmios)
extern int16         max_rref_ohms;     // RREF de la placa (ohmios)
extern unsigned int8 max_wire_count;    // 2, 3 o 4
extern unsigned int8 max_filter_50hz;   // 0=60 Hz ; 1=50 Hz
extern unsigned int8 max_auto_mode;     // 0=1-shot ; 1=continuo
extern unsigned int8 max_use_drdy;      // 0=tiempo ; 1=pin DRDY (si USE_DRDY=1)

//=============================================================================
//  API PUBLICA
//=============================================================================
//--- Configuracion en runtime (NO accede al SPI; aplicar con max_init()) ----
void max_set_defaults(void);
void max_set_sensor(int16 r0_ohms, int16 rref_ohms);
void max_set_wires(unsigned int8 wires);
void max_set_filter(unsigned int8 filter_50hz);
void max_set_auto_mode(unsigned int8 auto_mode);
void max_set_use_drdy(unsigned int8 use_drdy);

//--- Capa SPI y acceso directo a registros ----------------------------------
unsigned int8  max_spi_byte(unsigned int8 b);
void           max_write_reg(unsigned int8 reg, unsigned int8 val);
unsigned int8  max_read_reg(unsigned int8 reg);
unsigned int16 max_read16(unsigned int8 reg);
void           max_write16(unsigned int8 reg, unsigned int16 v);

//--- Configuracion, estado de fallos y VBIAS --------------------------------
unsigned int8 max_read_config(void);
void          max_write_config(unsigned int8 cfg);
unsigned int8 max_read_fault(void);
void          max_clear_fault(void);
void          max_set_bias(unsigned int8 on);
void          max_set_fault_detection(unsigned int8 mode);

//--- Umbrales de fallo ------------------------------------------------------
unsigned int16 max_ratio_to_threshold_code(unsigned int16 ratio_x100);
void max_set_thresholds_code(unsigned int16 high_code, unsigned int16 low_code);
void max_set_thresholds_ratio(unsigned int16 high_ratio_x100,
                              unsigned int16 low_ratio_x100);
void max_get_thresholds_code(unsigned int16 *high_code,
                             unsigned int16 *low_code);

//--- Inicializacion, deteccion de fallos y medicion -------------------------
void          max_init(void);
void          max_run_fault_cycle(unsigned int8 *fault);
unsigned int8 max_measure(unsigned int16 *raw, unsigned int8 *fault);

//--- Conversion (punto fijo, sin float) -------------------------------------
unsigned int32 max_raw_to_centiohm(unsigned int16 raw);
unsigned int16 max_raw_to_rn(unsigned int16 raw);
signed int32   max_rn_to_temp(unsigned int16 rn);
signed int32   max_raw_to_temp(unsigned int16 raw);

#endif // MAX31865_CODE_H

//=============================================================================
//  IMPLEMENTACION (compilar en UN solo archivo .c del proyecto)
//=============================================================================
#ifdef MAX31865_CODE_IMPLEMENTATION
#ifndef MAX31865_CODE_IMPLEMENTED
#define MAX31865_CODE_IMPLEMENTED

//=============================================================================
//  TABLA PT100 NORMALIZADA (IEC 60751 / Callendar-Van Dusen)
//  Unidad: 0.0001*R0  (para PT100 = 0.01 ohm).  -200 C a +850 C en pasos
//  de 10 C (106 puntos).  La interpolacion lineal entre puntos de 10 C
//  tiene error maximo teorico < 0.012 C en todo el rango.
//  R(T) = R0*(1 + A*T + B*T^2 + C*(T-100)*T^3), C solo para T < 0.
//  Tipo sin signo: el maximo es 39048 (R0*3.9048), no cabe en int16 con signo.
//=============================================================================
const unsigned int16 PT100_LUT[106] = {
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
//  VARIABLES DE CONFIGURACION EN RUNTIME
//=============================================================================
int16         max_r0_ohms       = MAX31865_R0_OHMS;
int16         max_rref_ohms     = MAX31865_RREF_OHMS;
unsigned int8 max_wire_count    = MAX31865_DEFAULT_WIRES;
unsigned int8 max_filter_50hz   = MAX31865_DEFAULT_FILTER_50HZ;
unsigned int8 max_auto_mode     = MAX31865_DEFAULT_AUTO_MODE;
unsigned int8 max_use_drdy      = MAX31865_DEFAULT_USE_DRDY;

void max_set_defaults(void)
{
   max_r0_ohms     = MAX31865_R0_OHMS;
   max_rref_ohms   = MAX31865_RREF_OHMS;
   max_wire_count  = MAX31865_DEFAULT_WIRES;
   max_filter_50hz = (MAX31865_DEFAULT_FILTER_50HZ != 0) ? 1 : 0;
   max_auto_mode   = (MAX31865_DEFAULT_AUTO_MODE != 0) ? 1 : 0;
   max_use_drdy    = (MAX31865_DEFAULT_USE_DRDY != 0) ? 1 : 0;
}

void max_set_sensor(int16 r0_ohms, int16 rref_ohms)
{
   if (r0_ohms > 0)   max_r0_ohms = r0_ohms;
   if (rref_ohms > 0) max_rref_ohms = rref_ohms;
}

void max_set_wires(unsigned int8 wires)
{
   if ((wires == 2) || (wires == 3) || (wires == 4))
      max_wire_count = wires;
}

void max_set_filter(unsigned int8 filter_50hz)
{
   max_filter_50hz = (filter_50hz != 0) ? 1 : 0;
}

void max_set_auto_mode(unsigned int8 auto_mode)
{
   max_auto_mode = (auto_mode != 0) ? 1 : 0;
}

void max_set_use_drdy(unsigned int8 use_drdy)
{
   max_use_drdy = (use_drdy != 0) ? 1 : 0;
}

//=============================================================================
//  SPI BIT-BANG - MAX31865 en modo SPI 1/3 (CPHA=1), CPOL=0 (SCLK reposo 0)
//  Con CPOL=0: SHIFT en flanco de subida, STROBE en flanco de bajada.
//  -> SDI se cambia antes de subir SCLK; el IC lo captura al bajar SCLK.
//  -> SDO se desplaza al subir SCLK; el PIC lo muestrea antes de bajar SCLK.
//=============================================================================
unsigned int8 max_spi_byte(unsigned int8 b)
{
   unsigned int8 i, r;
   r = 0;
   for (i = 0; i < 8; i++)
   {
      output_bit(MAX31865_SDI_PIN, b & 0x80);   // MOSI valido antes del flanco
      b <<= 1;
      delay_us(MAX31865_SPI_HALF_US);
      output_high(MAX31865_SCLK_PIN);           // SHIFT: SDO cambia aqui
      delay_us(MAX31865_SPI_HALF_US);
      r <<= 1;
      if (input(MAX31865_SDO_PIN)) r |= 1;      // muestreo de SDO (STROBE)
      output_low(MAX31865_SCLK_PIN);            // STROBE: el IC captura SDI
      delay_us(MAX31865_SPI_HALF_US);
   }
   return r;
}

//--- Escritura de un registro (direccion | 0x80) -----------------------------
void max_write_reg(unsigned int8 reg, unsigned int8 val)
{
   output_low(MAX31865_CS_PIN);
   delay_us(1);                                 // tCC >= 400 ns
   max_spi_byte((unsigned int8)(reg | REG_WRITE));
   max_spi_byte(val);
   delay_us(1);                                 // tCCH >= 100 ns
   output_high(MAX31865_CS_PIN);
   delay_us(2);                                 // tCWH >= 400 ns
}

//--- Lectura de un registro --------------------------------------------------
unsigned int8 max_read_reg(unsigned int8 reg)
{
   unsigned int8 v;
   output_low(MAX31865_CS_PIN);
   delay_us(1);
   max_spi_byte((unsigned int8)(reg & REG_ADDR_MASK));
   v = max_spi_byte(0xFF);                      // byte dummy para 8 relojes
   delay_us(1);
   output_high(MAX31865_CS_PIN);
   delay_us(2);
   return v;
}

//--- Lectura de 16 bits (auto-incremento de direccion, MSB primero) ----------
unsigned int16 max_read16(unsigned int8 reg)
{
   unsigned int16 v;
   output_low(MAX31865_CS_PIN);
   delay_us(1);
   max_spi_byte((unsigned int8)(reg & REG_ADDR_MASK));
   v = (unsigned int16)((unsigned int16)max_spi_byte(0xFF) << 8);
   v |= max_spi_byte(0xFF);                     // registro siguiente (LSB)
   delay_us(1);
   output_high(MAX31865_CS_PIN);
   delay_us(2);
   return v;
}

//--- Escritura de 16 bits (auto-incremento de direccion, MSB primero) --------
void max_write16(unsigned int8 reg, unsigned int16 v)
{
   output_low(MAX31865_CS_PIN);
   delay_us(1);
   max_spi_byte((unsigned int8)(reg | REG_WRITE));
   max_spi_byte((unsigned int8)(v >> 8));
   max_spi_byte((unsigned int8)v);
   delay_us(1);
   output_high(MAX31865_CS_PIN);
   delay_us(2);
}

//=============================================================================
//  ACCESO A CONFIGURACION, FALLOS Y VBIAS (lectura-modificacion-escritura)
//=============================================================================
unsigned int8 max_read_config(void)
{
   return max_read_reg(REG_CONFIG);
}

void max_write_config(unsigned int8 cfg)
{
   max_write_reg(REG_CONFIG, cfg);
}

unsigned int8 max_read_fault(void)
{
   return (unsigned int8)(max_read_reg(REG_FAULT) & FLT_MASK);
}

// Borra los bits de fallo latchados (D1=1) conservando modo/VBIAS/filtro/hilos.
void max_clear_fault(void)
{
   unsigned int8 c;
   c = (unsigned int8)(max_read_config() & 0xD3); // quita 1SHOT y D3:D2
   max_write_reg(REG_CONFIG, (unsigned int8)(c | CFG_CLEAR));
}

// Conecta/desconecta VBIAS conservando modo AUTO, hilos y filtro.
void max_set_bias(unsigned int8 on)
{
   unsigned int8 c;
   c = (unsigned int8)(max_read_config() & 0xD3); // quita 1SHOT, CLEAR y D3:D2
   if (on) c |= CFG_VBIAS; else c &= (unsigned int8)(~CFG_VBIAS);
   max_write_reg(REG_CONFIG, c);
}

// Selecciona el ciclo de deteccion: CFG_FAULT_NONE / AUTO / MAN1 / MAN2.
void max_set_fault_detection(unsigned int8 mode)
{
   unsigned int8 c;
   c = (unsigned int8)(max_read_config() & 0xD3);
   c |= (unsigned int8)(mode & 0x0C);
   max_write_reg(REG_CONFIG, c);
}

//=============================================================================
//  UMBRALES DE FALLO
//  El registro de 16 bits contiene el codigo ADC de 15 bits en bits 15:1
//  (bit 0 no se usa).  code = (ratio_x100/100) * R0/RREF * 32768
//=============================================================================
unsigned int16 max_ratio_to_threshold_code(unsigned int16 ratio_x100)
{
   unsigned int32 c;
   c = (unsigned int32)ratio_x100 * 32768UL / 100UL;
   c = c * (unsigned int16)max_r0_ohms / (unsigned int16)max_rref_ohms;
   if (c > 32767UL) c = 32767UL;
   return (unsigned int16)c;
}

void max_set_thresholds_code(unsigned int16 high_code, unsigned int16 low_code)
{
   max_write16(REG_HFT_MSB, (unsigned int16)((high_code & 0x7FFF) << 1));
   max_write16(REG_LFT_MSB, (unsigned int16)((low_code & 0x7FFF) << 1));
}

void max_set_thresholds_ratio(unsigned int16 high_ratio_x100,
                              unsigned int16 low_ratio_x100)
{
   max_set_thresholds_code(max_ratio_to_threshold_code(high_ratio_x100),
                           max_ratio_to_threshold_code(low_ratio_x100));
}

void max_get_thresholds_code(unsigned int16 *high_code,
                             unsigned int16 *low_code)
{
   *high_code = (unsigned int16)(max_read16(REG_HFT_MSB) >> 1);
   *low_code  = (unsigned int16)(max_read16(REG_LFT_MSB) >> 1);
}

//=============================================================================
//  HELPERS INTERNOS DE TIEMPO
//=============================================================================
static unsigned int8 max_oneshot_wait(void)
{
   return (max_filter_50hz != 0) ? 67 : 56;     // 50 Hz: 66+1 ; 60 Hz: 55+1
}

static unsigned int8 max_auto_wait(void)
{
   return (max_filter_50hz != 0) ? 22 : 18;     // 50 Hz: 21+1 ; 60 Hz: 17.6+
}

// Espera el fin de conversion.  Devuelve 1 = valida, 0 = timeout DRDY.
static unsigned int8 max_wait_conversion(unsigned int8 wait_ms)
{
#if (MAX31865_USE_DRDY)
   unsigned int8 t;
   if (max_use_drdy)
   {
      t = (unsigned int8)(wait_ms + 10);        // margen extra sobre peor caso
      while (input(MAX31865_DRDY_PIN) && t)
      {
         delay_ms(1);
         t--;
      }
      if (t == 0) return 0;
      return 1;
   }
#else
   (void)wait_ms;
#endif
   delay_ms(wait_ms);
   return 1;
}

//=============================================================================
//  INICIALIZACION: pines, umbrales (regs 0x03..0x06) y config (0x00)
//=============================================================================
void max_init(void)
{
   unsigned int8 base;

   output_high(MAX31865_CS_PIN);
   output_low(MAX31865_SCLK_PIN);
   output_low(MAX31865_SDI_PIN);
   input(MAX31865_SDO_PIN);
#if (MAX31865_USE_DRDY)
   input(MAX31865_DRDY_PIN);
#endif
   delay_ms(5);                                 // arranque del MAX31865

   max_set_thresholds_ratio(MAX31865_HIGH_RATIO_X100, MAX31865_LOW_RATIO_X100);

   base = 0;
   if (max_wire_count == 3) base |= CFG_3WIRE;
   if (max_filter_50hz)     base |= CFG_50HZ;

   if (max_auto_mode)
   {
      // Borrar fallos y estabilizar VBIAS antes de arrancar AUTO.
      max_write_reg(REG_CONFIG, (unsigned int8)(CFG_VBIAS | base | CFG_CLEAR));
      delay_ms(MAX31865_SETTLE_MS);
      max_write_reg(REG_CONFIG, (unsigned int8)(CFG_VBIAS | CFG_AUTO | base));
      // La primera conversion continua tarda el tiempo de una 1-shot.
      (void)max_wait_conversion(max_oneshot_wait());
      (void)max_read16(REG_RTD_MSB);            // consume el primer resultado
   }
   else
   {
      max_write_reg(REG_CONFIG, (unsigned int8)(base | CFG_CLEAR));
      (void)max_read16(REG_RTD_MSB);            // deja DRDY en alto
   }
}

//=============================================================================
//  CICLO MANUAL DE DETECCION DE FALLOS (datasheet pag. 14)
//  Paso 1: FORCE- cerrado  -> detecta REFIN- > 0.85*VBIAS (D5)
//  Paso 2: FORCE- abierto  -> detecta REFIN-/RTDIN- < 0.85*VBIAS (D4/D3)
//  Conserva los bits D7/D6 ya latchados durante la conversion.
//=============================================================================
void max_run_fault_cycle(unsigned int8 *fault)
{
   unsigned int8 base;
   base = 0;
   if (max_wire_count == 3) base |= CFG_3WIRE;
   if (max_filter_50hz)     base |= CFG_50HZ;

   max_write_reg(REG_CONFIG, (unsigned int8)(CFG_VBIAS | base | CFG_FAULT_MAN1));
   delay_ms(MAX31865_FAULT_DELAY_MS);
   max_write_reg(REG_CONFIG, (unsigned int8)(CFG_VBIAS | base | CFG_FAULT_MAN2));
   delay_ms(MAX31865_FAULT_DELAY_MS);
   *fault = (unsigned int8)(max_read_reg(REG_FAULT) & FLT_MASK);
}

//=============================================================================
//  MEDICION: una conversion y lectura de RTD (regs 0x01/0x02)
//  Devuelve 1 = valido, 0 = timeout DRDY (solo si se usa DRDY).
//  *raw = registros RTD (bit0 = Fault).  *fault = Fault Status (0x07).
//=============================================================================
unsigned int8 max_measure(unsigned int16 *raw, unsigned int8 *fault)
{
   unsigned int8 ok;
   unsigned int8 base;

   ok = 1;
   *fault = 0;

   base = 0;
   if (max_wire_count == 3) base |= CFG_3WIRE;
   if (max_filter_50hz)     base |= CFG_50HZ;

   if (max_auto_mode)
   {
      //--- Modo automatico continuo -----------------------------------------
      ok = max_wait_conversion(max_auto_wait());
      *raw = max_read16(REG_RTD_MSB);           // completa lectura -> DRDY alto
      if (*raw & 1)
      {
         // Salir de auto sin borrar D7/D6; ciclo manual (agrega D5/D4/D3),
         // limpiar y reanudar auto.
         max_run_fault_cycle(fault);
         max_write_reg(REG_CONFIG, (unsigned int8)(CFG_VBIAS | base | CFG_CLEAR));
         max_write_reg(REG_CONFIG, (unsigned int8)(CFG_VBIAS | CFG_AUTO | base));
#if (MAX31865_USE_DRDY)
         if (!max_use_drdy) delay_ms(max_oneshot_wait());
#else
         delay_ms(max_oneshot_wait());          // primera conversion tras AUTO
#endif
      }
      return ok;
   }
   else
   {
      //--- Modo 1-shot ------------------------------------------------------
      // 1) VBIAS on + borrar fallos latchados; esperar asentamiento.
      max_write_reg(REG_CONFIG, (unsigned int8)(CFG_VBIAS | base | CFG_CLEAR));
      delay_ms(MAX31865_SETTLE_MS);
      // 2) Lanzar una conversion (se dispara al subir CS tras el 1-shot).
      max_write_reg(REG_CONFIG, (unsigned int8)(CFG_VBIAS | CFG_1SHOT | base));
      // 3) Esperar resultado (DRDY o peor caso del datasheet + margen).
      ok = max_wait_conversion(max_oneshot_wait());
      // 4) Lectura de 0x01 y 0x02 en una sola trama: DRDY vuelve a alto.
      *raw = max_read16(REG_RTD_MSB);
      if (*raw & 1)
      {
         // 5) Ciclo manual de deteccion; conserva D7/D6 de esta conversion.
         max_run_fault_cycle(fault);
         // 6) VBIAS off + borrar fallos latchados.
         max_write_reg(REG_CONFIG, (unsigned int8)(base | CFG_CLEAR));
      }
      else
      {
         // 6) VBIAS off entre conversiones (bajo consumo).
         max_write_reg(REG_CONFIG, base);
      }
      return ok;
   }
}

//=============================================================================
//  CONVERSION ADC -> RESISTENCIA -> TEMPERATURA (punto fijo, sin float)
//  R = codigo * RREF / 2^15 ;  rn = R/R0 * 10000  (unidad 0.0001*R0)
//  La LUT PT100 esta normalizada a R/R0, sirve para PT100 y PT1000.
//=============================================================================
unsigned int32 max_raw_to_centiohm(unsigned int16 raw)
{
   unsigned int16 code;
   code = (unsigned int16)(raw >> 1);            // descarta el bit Fault (D0)
   // R en centiohmios: (code * RREF * 100 / 32768) = (code*RREF*25)/8192
   return ((unsigned int32)code * (unsigned int16)max_rref_ohms * 25UL + 4096UL) >> 13;
}

unsigned int16 max_raw_to_rn(unsigned int16 raw)
{
   unsigned int32 rc;
   rc = max_raw_to_centiohm(raw);
   // Normalizar a R/R0*10000 (0.0001*R0) para usar una sola tabla PT100.
   return (unsigned int16)((rc * 100UL + (unsigned int16)(max_r0_ohms / 2))
                           / (unsigned int16)max_r0_ohms);
}

signed int32 max_rn_to_temp(unsigned int16 rn)
{
   unsigned int8  lo, hi, mid;
   unsigned int16 span;
   unsigned int32 rem;
   signed int32   t;

   if (rn <= PT100_LUT[0])   return -20000L;    // -200.00 C
   if (rn >= PT100_LUT[105]) return  85000L;    // +850.00 C

   lo = 0;
   hi = 105;
   while ((unsigned int8)(hi - lo) > 1)
   {
      mid = (unsigned int8)((lo + hi) >> 1);
      if (rn >= PT100_LUT[mid]) lo = mid; else hi = mid;
   }
   span = (unsigned int16)(PT100_LUT[lo + 1] - PT100_LUT[lo]);
   t = (signed int32)lo * 1000L - 20000L;       // temperatura del punto base
   rem = ((unsigned int32)(rn - PT100_LUT[lo]) * 1000UL + (span >> 1)) / span;
   return t + (signed int32)rem;                // centi-grados C
}

signed int32 max_raw_to_temp(unsigned int16 raw)
{
   return max_rn_to_temp(max_raw_to_rn(raw));
}

#endif // MAX31865_CODE_IMPLEMENTED
#endif // MAX31865_CODE_IMPLEMENTATION
