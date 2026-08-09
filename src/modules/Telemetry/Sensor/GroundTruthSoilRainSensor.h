#pragma once
#include "configuration.h"
// Only built for boards that wire up the probe/gauge pins (currently heltec_v3) - other
// boards don't define these and would fail to compile the pin references below.
#if !MESHTASTIC_EXCLUDE_ENVIRONMENTAL_SENSOR && defined(SOIL_MOISTURE_ADC_PIN) && defined(RAIN_GAUGE_WAKE_PIN)

#include <cstdint>

// One report interval's worth of tips per ring-buffer slot. Sized for a fixed 15-minute
// telemetry report interval (see Global Constraints in the implementation plan).
#define GROUNDTRUTH_RAIN_RING_SLOTS 96 // 24h at 15 min/slot
#define GROUNDTRUTH_RAIN_1H_SLOTS 4    // 1h at 15 min/slot

// How long to sleep after a tip-only wake before checking in again. Bounds the worst-case
// delay to the next real telemetry report; see Task 4's "Known simplification" note.
#define GROUNDTRUTH_RAIN_WAKE_CATCHUP_MS (2UL * 60UL * 1000UL)

// Soil moisture calibration: raw analogRead() values from your specific probe.
// Fill in after Task 5, Step 1 (dry-air / submerged-in-water calibration).
#define GROUNDTRUTH_SOIL_ADC_DRY 0 // raw reading in open air
#define GROUNDTRUTH_SOIL_ADC_WET 0 // raw reading fully submerged in water

// mm of rainfall per tipping-bucket tip. Get this from your specific rain gauge's datasheet.
#define GROUNDTRUTH_RAIN_MM_PER_TIP 0.0f

// Incremented once per rain-gauge tip by the fast wake handler in main.cpp (setup()).
// Defined RTC_DATA_ATTR in GroundTruthSoilRainSensor.cpp so it survives deep sleep.
extern uint16_t groundtruthPendingRainTips;

#include "../mesh/generated/meshtastic/telemetry.pb.h"
#include "TelemetrySensor.h"

class GroundTruthSoilRainSensor : public TelemetrySensor
{
  public:
    GroundTruthSoilRainSensor();
    virtual bool getMetrics(meshtastic_Telemetry *measurement) override;
    virtual bool initDevice(TwoWire *bus, ScanI2C::FoundDevice *dev) override;
};

#endif
