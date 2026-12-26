///////////////////////////////////////////////////////////////////////////////
//  MAX31865_PIC16F1829_EJEMPLO.c
//  Ejemplo completo de uso de la libreria MAX31865_CODE.h con PIC16F1829
//  CCS C Compiler V5.115 (PCM)
//
//  QUE HACE ESTE EJEMPLO:
//    1) Inicializa el MAX31865 y muestra los 8 registros (0x00..0x07).
//    2) Prueba escritura/lectura de todos los parametros de configuracion:
//         - 2, 3 y 4 hilos (D4)
//         - Filtro 60 Hz / 50 Hz (D0)
//         - VBIAS on/off (D7)
//         - Ciclo de deteccion de fallos: NONE / AUTO / MAN1 / MAN2 (D3:D2)
//         - Conversion 1-shot con borrado de fallos (D5, D1)
//         - Conversion continua AUTO (D6)
//    3) Escribe y lee los umbrales de fallo alto/bajo (regs 0x03..0x06),
//       tanto por codigo ADC de 15 bits como por razon R/R0 x100.
//    4) Ejecuta el ciclo manual de deteccion de fallos y lee/borra el
//       registro de fallos (0x07), mostrando el significado de cada bit.
//    5) Lee los registros RTD (0x01/0x02) mediante max_measure() y muestra
//       la resistencia y la temperatura calculada (sin punto flotante).
//    6) Luego queda en un bucle midiendo cada 1 s y actualizando el LED.
//
//  CONEXIONES SUGERIDAS (PIC16F1829, 20 pines, VDD=3.3 V):
//    MAX31865 CS   -> RB4
//    MAX31865 SCLK -> RB5
//    MAX31865 SDI  <- RB6 (MOSI PIC -> SDI MAX31865)
//    MAX31865 SDO  -> RB7 (MISO MAX31865 -> PIC)
//    MAX31865 DRDY -> RA5 (OPCIONAL: poner MAX31865_USE_DRDY 1 y
//                          MAX31865_DEFAULT_USE_DRDY 1 si se conecta)
//    LED estado    -> RC0 (1 = conversion valida)
//    UART TX       -> RC6 (115200 8N1)  -> monitor serie / terminal
//    UART RX       -> RC7 (no se usa en este ejemplo)
//    RTD 4 hilos: E+->FORCE+, S+->RTDIN+, S-->RTDIN-, E-->FORCE-
//    RREF = 430 ohm entre BIAS/REFIN+ y REFIN-/ISENSOR (R2 de la placa)
//
//  ALIMENTACION: el MAX31865 admite 3.0-3.6 V (abs. max 4.0 V). Alimentar
//  PIC16F1829 y MAX31865 a 3.3 V, o adaptar niveles SPI si el PIC va a 5 V.
//
//  IMPORTANTE:
//    - MAX31865_CODE.h debe estar en la misma carpeta que este archivo
//      (o en una carpeta incluida en el proyecto CCS).
//    - La implementacion de la libreria se compila aqui con
//      #define MAX31865_CODE_IMPLEMENTATION (en un solo .c del proyecto).
//    - Salida por UART a 115200 baudios; el terminal debe aceptar \r\n.
///////////////////////////////////////////////////////////////////////////////

#include <16F1829.h>

#fuses INTRC_IO, NOWDT, NOMCLR, PUT, BROWNOUT
#use delay(internal=16000000)          // oscilador interno 16 MHz
#use rs232(baud=115200, xmit=PIN_C6, rcv=PIN_C7)

//=============================================================================
//  CONFIGURACION DE LA LIBRERIA (antes de #include "MAX31865_CODE.h")
//=============================================================================
#define MAX31865_CS_PIN                PIN_B4
#define MAX31865_SCLK_PIN              PIN_B5
#define MAX31865_SDI_PIN               PIN_B6
#define MAX31865_SDO_PIN               PIN_B7
#define MAX31865_DRDY_PIN              PIN_A5   // solo se compila si USE_DRDY=1

#define MAX31865_USE_DRDY              0        // 1 = usar pin DRDY ; 0 = tiempo
#define MAX31865_DEFAULT_USE_DRDY      0        // valor inicial de max_use_drdy

#define MAX31865_R0_OHMS               100      // PT100 ; PT1000 = 1000
#define MAX31865_RREF_OHMS             430      // RREF de la placa
#define MAX31865_DEFAULT_WIRES         4        // 2, 3 o 4 hilos
#define MAX31865_DEFAULT_FILTER_50HZ   0        // 0 = 60 Hz ; 1 = 50 Hz
#define MAX31865_DEFAULT_AUTO_MODE     0        // 0 = 1-shot ; 1 = continuo
#define MAX31865_SPI_HALF_US           2        // SCLK 250 kHz (max IC 5 MHz)

#define LED_OK                         PIN_C0

#define MAX31865_CODE_IMPLEMENTATION
#include "MAX31865_CODE.h"

//=============================================================================
//  UTILIDADES DE IMPRESION POR UART (sin printf de hex/flotantes)
//=============================================================================
void print_hex8(unsigned int8 v)
{
   unsigned int8 n;
   n = v >> 4;
   putc((n < 10) ? (char)('0' + n) : (char)('A' + n - 10));
   n = v & 0x0F;
   putc((n < 10) ? (char)('0' + n) : (char)('A' + n - 10));
}

void print_hex16(unsigned int16 v)
{
   print_hex8((unsigned int8)(v >> 8));
   print_hex8((unsigned int8)v);
}

void print_fault_flags(unsigned int8 fs)
{
   printf("  Fault Status = 0x");
   print_hex8(fs);
   printf(" :");
   if (fs & FLT_HIGH)       printf(" RTD_HIGH");
   if (fs & FLT_LOW)        printf(" RTD_LOW");
   if (fs & FLT_REFIN_HIGH) printf(" REFIN_HIGH");
   if (fs & FLT_REFIN_LOW)  printf(" REFIN_LOW");
   if (fs & FLT_RTDIN_LOW)  printf(" RTDIN_LOW");
   if (fs & FLT_OVUV)       printf(" OV/UV");
   if ((fs & FLT_MASK) == 0) printf(" sin fallo");
   printf("\r\n");
}

//=============================================================================
//  LECTURA DE TODOS LOS REGISTROS 0x00..0x07
//=============================================================================
void dump_all_registers(void)
{
   unsigned int8 r;

   printf("\r\n--- Registros MAX31865 0x00..0x07 ---\r\n");
   for (r = 0; r <= 7; r++)
   {
      printf("  Reg [0x0");
      putc((char)('0' + r));
      printf("] = 0x");
      print_hex8(max_read_reg(r));
      printf("\r\n");
   }
   printf("  RTD 16b [0x01/0x02] = 0x");
   print_hex16(max_read16(REG_RTD_MSB));
   printf("\r\n");
   printf("  HFT 16b [0x03/0x04] = 0x");
   print_hex16(max_read16(REG_HFT_MSB));
   printf("\r\n");
   printf("  LFT 16b [0x05/0x06] = 0x");
   print_hex16(max_read16(REG_LFT_MSB));
   printf("\r\n");
}

//=============================================================================
//  MEDICION Y VISUALIZACION DE RESULTADOS
//=============================================================================
void measure_and_print(void)
{
   unsigned int16 raw, rn;
   unsigned int8  fs, ok;
   unsigned int32 rc, v;
   unsigned int16 whole;
   unsigned int8  frac;
   signed int32   t;

   ok = max_measure(&raw, &fs);

   if (!ok)
   {
      output_low(LED_OK);
      printf("  ERROR: timeout esperando DRDY\r\n");
      return;
   }

   printf("  RTD raw [0x01/0x02] = 0x");
   print_hex16(raw);
   printf("  (bit0 fallo = %u)\r\n", (unsigned int8)(raw & 1));

   if (raw & 1)
   {
      output_low(LED_OK);
      printf("  MAX31865 reporto FALLO de RTD\r\n");
      print_fault_flags(fs);
      return;
   }

   output_high(LED_OK);

   rc = max_raw_to_centiohm(raw);
   rn = max_raw_to_rn(raw);
   t  = max_rn_to_temp(rn);

   whole = (unsigned int16)(rc / 100UL);
   frac  = (unsigned int8)(rc % 100UL);
   printf("  R = %lu.%02lu ohm\r\n", whole, (unsigned int16)frac);

   printf("  R/R0 x10000 = %lu\r\n", rn);

   v = (t < 0) ? (unsigned int32)(-t) : (unsigned int32)t;
   if (t < 0)
      printf("  T = -%lu.%02lu C\r\n",
             (unsigned int16)(v / 100UL), (unsigned int16)(v % 100UL));
   else
      printf("  T = %lu.%02lu C\r\n",
             (unsigned int16)(v / 100UL), (unsigned int16)(v % 100UL));
}

//=============================================================================
//  LECTURA/ESCRITURA DE PARAMETROS DE CONFIGURACION (registro 0x00)
//=============================================================================
void demo_config_bits(void)
{
   unsigned int8 w, v, cfg;

   printf("\r\n--- [2] Configuracion 0x00: hilos 2/3/4 y filtro 50/60 Hz ---\r\n");

   for (w = 2; w <= 4; w++)
   {
      max_set_wires(w);
      cfg = (w == 3) ? CFG_3WIRE : 0x00;
      max_write_config((unsigned int8)(cfg | CFG_CLEAR)); // VBIAS off, 1-shot off
      v = max_read_config();
      printf("  Wires=%u -> CFG=0x", w);
      print_hex8(v);
      printf("  (3WIRE=%u)\r\n", (unsigned int8)((v & CFG_3WIRE) ? 1 : 0));
   }

   max_write_config(CFG_50HZ);
   v = max_read_config();
   printf("  Filtro 50 Hz -> CFG=0x"); print_hex8(v);
   printf("  (50HZ=%u)\r\n", (unsigned int8)((v & CFG_50HZ) ? 1 : 0));

   max_write_config(0x00);
   v = max_read_config();
   printf("  Filtro 60 Hz -> CFG=0x"); print_hex8(v);
   printf("  (50HZ=%u)\r\n", (unsigned int8)((v & CFG_50HZ) ? 1 : 0));

   printf("\r\n--- [2b] Configuracion 0x00: VBIAS, 1SHOT, AUTO y D3:D2 ---\r\n");

   max_set_bias(1);
   v = max_read_config();
   printf("  VBIAS ON  -> CFG=0x"); print_hex8(v);
   printf("  (VBIAS=%u)\r\n", (unsigned int8)((v & CFG_VBIAS) ? 1 : 0));

   max_set_bias(0);
   v = max_read_config();
   printf("  VBIAS OFF -> CFG=0x"); print_hex8(v);
   printf("  (VBIAS=%u)\r\n", (unsigned int8)((v & CFG_VBIAS) ? 1 : 0));

   max_set_fault_detection(CFG_FAULT_NONE);
   v = max_read_config();
   printf("  FaultDet NONE -> CFG=0x"); print_hex8(v);
   printf(" (D3:D2=%u)\r\n", (unsigned int8)((v >> 2) & 0x03));

   max_set_fault_detection(CFG_FAULT_AUTO);
   v = max_read_config();
   printf("  FaultDet AUTO -> CFG=0x"); print_hex8(v);
   printf(" (D3:D2=%u)\r\n", (unsigned int8)((v >> 2) & 0x03));

   max_set_fault_detection(CFG_FAULT_MAN1);
   v = max_read_config();
   printf("  FaultDet MAN1 -> CFG=0x"); print_hex8(v);
   printf(" (D3:D2=%u)\r\n", (unsigned int8)((v >> 2) & 0x03));

   max_set_fault_detection(CFG_FAULT_MAN2);
   v = max_read_config();
   printf("  FaultDet MAN2 -> CFG=0x"); print_hex8(v);
   printf(" (D3:D2=%u)\r\n", (unsigned int8)((v >> 2) & 0x03));

   max_set_fault_detection(CFG_FAULT_NONE);
   printf("\r\n  Prueba directa 1SHOT (D5) + CLEAR (D1):\r\n");
   // 1-shot requiere VBIAS; se lanza y se espera el peor caso (60 Hz = 56 ms)
   max_write_reg(REG_CONFIG, (unsigned int8)(CFG_VBIAS | CFG_1SHOT | CFG_CLEAR));
   v = max_read_config();
   printf("    CFG tras lanzar 1SHOT = 0x"); print_hex8(v); printf("\r\n");
   delay_ms(60);
   (void)max_read16(REG_RTD_MSB);
   max_write_config(0x00);                 // VBIAS off
}

//=============================================================================
//  DEMO DE UMBRALES DE FALLO (0x03..0x06)
//=============================================================================
void demo_thresholds(void)
{
   unsigned int16 hi, lo, code_hi, code_lo;

   printf("\r\n--- [3] Umbrales de fallo 0x03..0x06 ---\r\n");

   // Valores reales de la placa: 3.95*R0 (alto) y 0.18*R0 (bajo)
   max_set_thresholds_ratio(MAX31865_HIGH_RATIO_X100, MAX31865_LOW_RATIO_X100);
   max_get_thresholds_code(&hi, &lo);

   printf("  Ratio alto=%lu%% , bajo=%lu%%\r\n",
          (unsigned int16)MAX31865_HIGH_RATIO_X100,
          (unsigned int16)MAX31865_LOW_RATIO_X100);
   printf("  Codigo ADC 15b: alto=0x"); print_hex16(hi);
   printf(" bajo=0x"); print_hex16(lo); printf("\r\n");
   printf("  Reg HFT [0x03/0x04] = 0x");
   print_hex16(max_read16(REG_HFT_MSB)); printf("\r\n");
   printf("  Reg LFT [0x05/0x06] = 0x");
   print_hex16(max_read16(REG_LFT_MSB)); printf("\r\n");

   // Escritura/lectura directa con patrones conocidos
   code_hi = 0x1234;
   code_lo = 0x0ABC;
   max_set_thresholds_code(code_hi, code_lo);
   max_get_thresholds_code(&hi, &lo);
   printf("  Escrito por codigo:   alto=0x"); print_hex16(code_hi);
   printf(" bajo=0x"); print_hex16(code_lo); printf("\r\n");
   printf("  Leido de vuelta:      alto=0x"); print_hex16(hi);
   printf(" bajo=0x"); print_hex16(lo); printf("\r\n");
   printf("  Reg HFT=0x"); print_hex16(max_read16(REG_HFT_MSB));
   printf("  Reg LFT=0x"); print_hex16(max_read16(REG_LFT_MSB));
   printf("\r\n");

   // Restaurar umbrales reales antes de medir
   max_set_thresholds_ratio(MAX31865_HIGH_RATIO_X100, MAX31865_LOW_RATIO_X100);
}

//=============================================================================
//  DEMO DE CICLO MANUAL DE FALLOS Y BORRADO (registro 0x07)
//=============================================================================
void demo_fault_cycle(void)
{
   unsigned int8 fs, v;

   printf("\r\n--- [4] Deteccion de fallos y registro 0x07 ---\r\n");

   max_run_fault_cycle(&fs);
   printf("  Ciclo manual MAN1->MAN2 ejecutado\r\n");
   printf("  Estado devuelto = 0x"); print_hex8(fs); printf("\r\n");
   print_fault_flags(fs);

   v = max_read_reg(REG_FAULT);
   printf("  Lectura directa reg 0x07 = 0x"); print_hex8(v); printf("\r\n");

   max_clear_fault();
   max_set_bias(0);                        // dejar VBIAS apagado tras el ciclo
   v = max_read_fault();
   printf("  Tras max_clear_fault(): reg 0x07 = 0x"); print_hex8(v); printf("\r\n");
}

//=============================================================================
//  DEMO DE MODO CONTINUO AUTO (D6) Y 1-SHOT (D5)
//=============================================================================
void demo_auto_mode(void)
{
   unsigned int8 v;

   printf("\r\n--- [5] Modo continuo AUTO (D6) ---\r\n");

   max_set_wires(4);
   max_set_filter(0);
   max_set_auto_mode(1);
   max_init();
   v = max_read_config();
   printf("  CFG en AUTO = 0x"); print_hex8(v);
   printf("  (AUTO=%u VBIAS=%u)\r\n",
          (unsigned int8)((v & CFG_AUTO) ? 1 : 0),
          (unsigned int8)((v & CFG_VBIAS) ? 1 : 0));

   measure_and_print();

   // Volver al modo normal 1-shot
   max_set_auto_mode(0);
   max_init();
   v = max_read_config();
   printf("  CFG de vuelta en 1-shot = 0x"); print_hex8(v);
   printf("  (AUTO=%u)\r\n", (unsigned int8)((v & CFG_AUTO) ? 1 : 0));
}

//=============================================================================
//  PRINCIPAL
//=============================================================================
void main(void)
{
   setup_oscillator(OSC_16MHZ);
   output_low(LED_OK);

   printf("\r\n\r\n==============================================\r\n");
   printf(" MAX31865 + PIC16F1829 - demo libreria CCS C  \r\n");
   printf("==============================================\r\n");

   //--- [1] Configuracion inicial mediante la API en runtime ----------------
   max_set_defaults();                     // parte de los valores por defecto
   max_set_sensor(100, 430);               // PT100, RREF = 430 ohm
   max_set_wires(4);                       // 4 hilos
   max_set_filter(0);                      // 60 Hz
   max_set_auto_mode(0);                   // 1-shot
   max_set_use_drdy(0);                    // espera temporizada
   max_init();

   printf("\r\n--- [1] Inicializacion y lectura inicial de registros ---\r\n");
   dump_all_registers();

   //--- [2] Escritura/lectura de todos los bits de configuracion ------------
   demo_config_bits();

   //--- [3] Umbrales de fallo ------------------------------------------------
   demo_thresholds();

   //--- [4] Deteccion de fallos ----------------------------------------------
   demo_fault_cycle();

   //--- [5] Conversion en modo continuo AUTO ---------------------------------
   demo_auto_mode();

   //--- [6] Medicion en modo normal 1-shot -----------------------------------
   printf("\r\n--- [6] Medicion 1-shot y conversion a R/T ---\r\n");
   measure_and_print();
   printf("\r\n--- Registros finales ---\r\n");
   dump_all_registers();

   //--- [7] Bucle principal: una medicion por segundo ------------------------
   printf("\r\n--- [7] Bucle de medicion continua (1 s) ---\r\n");
   while (TRUE)
   {
      measure_and_print();
      delay_ms(1000);
   }
}
