// SIM7000G modem UART + control pins (LilyGO T-SIM7000G, verify against your board revision)
#define MODEM_TX 27
#define MODEM_RX 26
#define MODEM_PWRKEY 4
#define MODEM_FLIGHT 25
#define BATTERY_PIN 35
#define ADC_CHANNEL ADC_CHANNEL_7 // GPIO35 = ADC1 channel 7 on plain ESP32; required by src/Power.cpp when BATTERY_PIN
                                  // is defined (not in the brief's original listing - matches tlora_v1_3/tlora_v2/
                                  // tbeam_v07/diy/v1/station-g1, all plain-ESP32 variants using pin 35 for battery sense)
#define ADC_MULTIPLIER 2.0 // T-SIM7000G uses a simple 1:1 divider unless your revision differs - verify

// LilyGO LoRa Shield (SX1276) radio pins - do not omit any of these, see Step 2's note on
// why this codebase's ESP32-wide SPI defaults are unsafe for this specific board
#define LORA_CS 5
#define LORA_RESET 12
#define LORA_DIO0 32
#define LORA_DIO1 33
#define LORA_DIO2 34
#define LORA_SCK 18
#define LORA_MISO 19
#define LORA_MOSI 23
#define USE_RF95
