#pragma once
#include "configuration.h"
// Only built for the T-SIM7000G gateway board - other boards don't have this modem wired up.
#if defined(T_SIM7000G_LORA)

#include "mesh/MeshModule.h"
#include "concurrency/OSThread.h"
#include "CellularModem.h"

#define GROUNDTRUTH_UPLOAD_INTERVAL_MS (20UL * 60UL * 1000UL)
#define GROUNDTRUTH_MAX_BATCHED_READINGS 64 // oldest dropped first beyond this, see Task 5

// Set these to your actual Cloud Run URL and API key before deploying - see
// docs/superpowers/specs/2026-08-05-lora-gateway-design.md for the payload contract these
// values are sent with.
#define GROUNDTRUTH_UPLOAD_URL "https://example-placeholder.a.run.app/ingest"
#define GROUNDTRUTH_UPLOAD_API_KEY "replace-with-real-key"

struct GroundTruthReading {
    uint32_t nodeId;
    uint32_t receivedAtUnixSecs;
    bool hasBatteryLevel;
    uint32_t batteryLevel;
    bool hasVoltage;
    float voltage;
    bool hasSoilMoisture;
    uint32_t soilMoisture;
    bool hasRainfall1h;
    float rainfall1h;
    bool hasRainfall24h;
    float rainfall24h;
    bool hasTemperature;
    float temperature;
    bool hasRelativeHumidity;
    float relativeHumidity;
};

class CellularUplinkModule : public MeshModule, private concurrency::OSThread
{
  public:
    CellularUplinkModule();

  protected:
    virtual bool wantPacket(const meshtastic_MeshPacket *p) override;
    virtual ProcessMessage handleReceived(const meshtastic_MeshPacket &mp) override;
    virtual int32_t runOnce() override;

  private:
    // Serializes pendingReadings (Task 5 adds the drop-oldest-on-overflow behavior here) into
    // the JSON batch body from the design spec and returns it.
    String buildBatchJson();

    CellularModem modem;
    GroundTruthReading pendingReadings[GROUNDTRUTH_MAX_BATCHED_READINGS];
    uint8_t pendingCount = 0;
};

extern CellularUplinkModule *cellularUplinkModule;

#endif
