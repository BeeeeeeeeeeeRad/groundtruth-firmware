#include "configuration.h"
#if !MESHTASTIC_EXCLUDE_ENVIRONMENTAL_SENSOR

#include "GroundTruthSoilRainSensor.h"

// Incremented by the fast tip-wake short-circuit in main.cpp (setup()). RTC_DATA_ATTR so it
// survives deep sleep between the tip and the next full telemetry report. The sensor class
// that drains this counter into meshtastic_Telemetry is added in Task 5.
RTC_DATA_ATTR uint16_t groundtruthPendingRainTips = 0;

#endif
