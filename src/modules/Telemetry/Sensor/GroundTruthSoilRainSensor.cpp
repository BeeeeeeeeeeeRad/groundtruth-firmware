#include "configuration.h"
#if !MESHTASTIC_EXCLUDE_ENVIRONMENTAL_SENSOR && defined(SOIL_MOISTURE_ADC_PIN) && defined(RAIN_GAUGE_WAKE_PIN)

#include "GroundTruthSoilRainSensor.h"
#include "../mesh/generated/meshtastic/telemetry.pb.h"
#include <Arduino.h>
#include <algorithm>

// Incremented by the fast tip-wake short-circuit in main.cpp (setup()). RTC_DATA_ATTR so it
// survives deep sleep between the tip and the next full telemetry report.
RTC_DATA_ATTR uint16_t groundtruthPendingRainTips = 0;
RTC_DATA_ATTR static uint8_t groundtruthRainRing[GROUNDTRUTH_RAIN_RING_SLOTS] = {0};
RTC_DATA_ATTR static uint8_t groundtruthRainRingIndex = 0;

GroundTruthSoilRainSensor::GroundTruthSoilRainSensor()
    : TelemetrySensor(meshtastic_TelemetrySensorType_SENSOR_UNSET, "GroundTruth")
{
}

bool GroundTruthSoilRainSensor::initDevice(TwoWire *bus, ScanI2C::FoundDevice *dev)
{
    analogSetPinAttenuation(SOIL_MOISTURE_ADC_PIN, ADC_11db); // full 0-3.3V range
    pinMode(RAIN_GAUGE_WAKE_PIN, INPUT_PULLUP);
    status = 1; // not I2C - if initDevice() ran at all, treat the sensor as present
    initialized = true;
    return true;
}

// A disconnected or shorted probe reads far outside the dry/wet calibration range (near 0 or
// near the ADC's full-scale value) rather than gently clamping at an edge. Treat readings more
// than this many counts outside the calibrated range as a failed sensor, not real data - per
// the design spec, one bad reading should omit that field rather than send a garbage value.
#define GROUNDTRUTH_SOIL_ADC_FAULT_MARGIN 200

bool GroundTruthSoilRainSensor::getMetrics(meshtastic_Telemetry *measurement)
{
    // --- Soil moisture ---
    int32_t raw = analogRead(SOIL_MOISTURE_ADC_PIN);

    // GROUNDTRUTH_SOIL_ADC_DRY/WET are still placeholders (both 0) until a probe is wired up
    // and calibrated per Task 5 Step 1. Equal dry/wet bounds would divide by zero in map()
    // below, so treat "uncalibrated" as its own always-omit case rather than reaching that.
    if (GROUNDTRUTH_SOIL_ADC_DRY == GROUNDTRUTH_SOIL_ADC_WET) {
        LOG_WARN("GroundTruth: soil moisture not calibrated yet (raw %d) - omitting", (int)raw);
    } else {
        int32_t loBound = std::min(GROUNDTRUTH_SOIL_ADC_DRY, GROUNDTRUTH_SOIL_ADC_WET) - GROUNDTRUTH_SOIL_ADC_FAULT_MARGIN;
        int32_t hiBound = std::max(GROUNDTRUTH_SOIL_ADC_DRY, GROUNDTRUTH_SOIL_ADC_WET) + GROUNDTRUTH_SOIL_ADC_FAULT_MARGIN;

        if (raw < loBound || raw > hiBound) {
            LOG_WARN("GroundTruth: soil moisture raw=%d outside calibrated range, probe may be disconnected - omitting",
                      (int)raw);
        } else {
            int32_t percent = map(raw, GROUNDTRUTH_SOIL_ADC_DRY, GROUNDTRUTH_SOIL_ADC_WET, 0, 100);
            percent = std::max<int32_t>(0, std::min<int32_t>(100, percent));

            measurement->variant.environment_metrics.has_soil_moisture = true;
            measurement->variant.environment_metrics.soil_moisture = (uint32_t)percent;
        }
    }

    // --- Rain gauge: drain the tip count accumulated since the last report into this
    // report's ring-buffer slot, then sum the trailing 1h/24h windows ---
    groundtruthRainRing[groundtruthRainRingIndex] = (uint8_t)std::min<uint16_t>(groundtruthPendingRainTips, 255);
    groundtruthPendingRainTips = 0;
    groundtruthRainRingIndex = (groundtruthRainRingIndex + 1) % GROUNDTRUTH_RAIN_RING_SLOTS;

    uint32_t tips1h = 0, tips24h = 0;
    for (uint8_t i = 0; i < GROUNDTRUTH_RAIN_RING_SLOTS; i++) {
        uint8_t idx = (groundtruthRainRingIndex + GROUNDTRUTH_RAIN_RING_SLOTS - 1 - i) % GROUNDTRUTH_RAIN_RING_SLOTS;
        tips24h += groundtruthRainRing[idx];
        if (i < GROUNDTRUTH_RAIN_1H_SLOTS)
            tips1h += groundtruthRainRing[idx];
    }

    measurement->variant.environment_metrics.has_rainfall_1h = true;
    measurement->variant.environment_metrics.has_rainfall_24h = true;
    measurement->variant.environment_metrics.rainfall_1h = tips1h * GROUNDTRUTH_RAIN_MM_PER_TIP;
    measurement->variant.environment_metrics.rainfall_24h = tips24h * GROUNDTRUTH_RAIN_MM_PER_TIP;

    LOG_INFO("GroundTruth: soil_valid=%d (raw %d), rain 1h=%.2fmm 24h=%.2fmm",
              (int)measurement->variant.environment_metrics.has_soil_moisture, (int)raw,
              measurement->variant.environment_metrics.rainfall_1h, measurement->variant.environment_metrics.rainfall_24h);

    return true;
}

#endif
