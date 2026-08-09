#include "configuration.h"
#if defined(T_SIM7000G_LORA)

#include "CellularUplinkModule.h"
#include "mesh/generated/meshtastic/telemetry.pb.h"
#include "gps/RTC.h"
#include "NodeDB.h"
#include <ArduinoJson.h>

CellularUplinkModule *cellularUplinkModule;

CellularUplinkModule::CellularUplinkModule()
    : MeshModule("GroundTruthCellularUplink"), concurrency::OSThread("GroundTruthCellularUplink")
{
    isPromiscuous = true; // observe all telemetry on the mesh, not just packets addressed to us
}

bool CellularUplinkModule::wantPacket(const meshtastic_MeshPacket *p)
{
    return p->decoded.portnum == meshtastic_PortNum_TELEMETRY_APP;
}

ProcessMessage CellularUplinkModule::handleReceived(const meshtastic_MeshPacket &mp)
{
    meshtastic_Telemetry t = meshtastic_Telemetry_init_zero;
    if (!pb_decode_from_bytes(mp.decoded.payload.bytes, mp.decoded.payload.size, &meshtastic_Telemetry_msg, &t))
        return ProcessMessage::CONTINUE;
    if (t.which_variant != meshtastic_Telemetry_environment_metrics_tag)
        return ProcessMessage::CONTINUE;

    if (pendingCount >= GROUNDTRUTH_MAX_BATCHED_READINGS) {
        LOG_WARN("GroundTruth: upload batch full, dropping oldest reading");
        memmove(&pendingReadings[0], &pendingReadings[1], sizeof(GroundTruthReading) * (GROUNDTRUTH_MAX_BATCHED_READINGS - 1));
        pendingCount--;
    }

    const auto &m = t.variant.environment_metrics;
    GroundTruthReading &r = pendingReadings[pendingCount++];
    r.nodeId = mp.from;
    r.receivedAtUnixSecs = getTime();
    r.hasBatteryLevel = false; // device metrics arrive as a separate telemetry variant, not read here
    r.hasVoltage = m.has_voltage;
    r.voltage = m.voltage;
    r.hasSoilMoisture = m.has_soil_moisture;
    r.soilMoisture = m.soil_moisture;
    r.hasRainfall1h = m.has_rainfall_1h;
    r.rainfall1h = m.rainfall_1h;
    r.hasRainfall24h = m.has_rainfall_24h;
    r.rainfall24h = m.rainfall_24h;
    r.hasTemperature = m.has_temperature;
    r.temperature = m.temperature;
    r.hasRelativeHumidity = m.has_relative_humidity;
    r.relativeHumidity = m.relative_humidity;

    LOG_INFO("GroundTruth: buffered reading from node !%08x (%u pending)", r.nodeId, pendingCount);
    return ProcessMessage::CONTINUE;
}

// Sized for the worst case (GROUNDTRUTH_MAX_BATCHED_READINGS readings in one batch); typical
// batches with a handful of sensor nodes reporting every 15-30 min will use a small fraction
// of this. ArduinoJson v6 (pinned - see Task 3 Step 1) requires an explicit capacity up front,
// unlike v7's auto-sizing JsonDocument.
#define GROUNDTRUTH_JSON_CAPACITY 8192

String CellularUplinkModule::buildBatchJson()
{
    DynamicJsonDocument doc(GROUNDTRUTH_JSON_CAPACITY);
    char gatewayId[12];
    snprintf(gatewayId, sizeof(gatewayId), "!%08x", myNodeInfo.my_node_num);
    doc["gateway_id"] = gatewayId;

    char sentAt[25];
    time_t now = getTime();
    strftime(sentAt, sizeof(sentAt), "%Y-%m-%dT%H:%M:%SZ", gmtime(&now));
    doc["batch_sent_at"] = sentAt;

    JsonArray readings = doc.createNestedArray("readings");
    for (uint8_t i = 0; i < pendingCount; i++) {
        const GroundTruthReading &r = pendingReadings[i];
        JsonObject o = readings.createNestedObject();
        char nodeId[12];
        snprintf(nodeId, sizeof(nodeId), "!%08x", r.nodeId);
        o["node_id"] = nodeId;

        // NOTE: this fork's meshtastic_NodeInfoLite flattens the old nested `user` submessage
        // directly onto the struct (short_name/long_name live on NodeInfoLite itself, presence
        // tracked via the bitfield helper below) rather than a has_user/user.short_name pair -
        // see src/mesh/NodeDB.h's nodeInfoLiteHasUser(), the established idiom used throughout
        // this codebase (e.g. src/modules/SerialModule.cpp, src/mesh/Router.cpp).
        meshtastic_NodeInfoLite *info = nodeDB->getMeshNode(r.nodeId);
        if (info && nodeInfoLiteHasUser(info))
            o["node_name"] = info->short_name;
        else
            o["node_name"] = nullptr;

        char receivedAt[25];
        time_t rt = r.receivedAtUnixSecs;
        strftime(receivedAt, sizeof(receivedAt), "%Y-%m-%dT%H:%M:%SZ", gmtime(&rt));
        o["received_at"] = receivedAt;

        // ArduinoJson v6 needs the null case assigned separately from the value case - a
        // ternary with mismatched branch types (numeric vs nullptr) won't compile.
        if (r.hasBatteryLevel)
            o["battery_level"] = r.batteryLevel;
        else
            o["battery_level"] = nullptr;
        if (r.hasVoltage)
            o["voltage"] = r.voltage;
        else
            o["voltage"] = nullptr;
        if (r.hasSoilMoisture)
            o["soil_moisture"] = r.soilMoisture;
        else
            o["soil_moisture"] = nullptr;
        if (r.hasRainfall1h)
            o["rainfall_1h_mm"] = r.rainfall1h;
        else
            o["rainfall_1h_mm"] = nullptr;
        if (r.hasRainfall24h)
            o["rainfall_24h_mm"] = r.rainfall24h;
        else
            o["rainfall_24h_mm"] = nullptr;
        if (r.hasTemperature)
            o["temperature_c"] = r.temperature;
        else
            o["temperature_c"] = nullptr;
        if (r.hasRelativeHumidity)
            o["relative_humidity"] = r.relativeHumidity;
        else
            o["relative_humidity"] = nullptr;
    }

    String out;
    serializeJson(doc, out);
    return out;
}

int32_t CellularUplinkModule::runOnce()
{
    if (pendingCount == 0)
        return GROUNDTRUTH_UPLOAD_INTERVAL_MS;

    if (!modem.begin() || !modem.connect(60000)) {
        LOG_WARN("GroundTruth: cellular unavailable this cycle, will retry next interval");
        return GROUNDTRUTH_UPLOAD_INTERVAL_MS;
    }

    String body = buildBatchJson();
    int status = modem.postJson(GROUNDTRUTH_UPLOAD_URL, GROUNDTRUTH_UPLOAD_API_KEY, body.c_str(), body.length());
    modem.powerOff();

    if (status >= 200 && status < 300) {
        LOG_INFO("GroundTruth: uploaded %u readings, status %d", pendingCount, status);
        pendingCount = 0;
    } else {
        LOG_WARN("GroundTruth: upload failed (status %d), keeping %u readings for retry", status, pendingCount);
    }

    return GROUNDTRUTH_UPLOAD_INTERVAL_MS;
}

#endif
