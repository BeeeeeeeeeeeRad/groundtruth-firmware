#pragma once
// Only built for the T-SIM7000G gateway board - other boards don't have this modem wired up.
#if defined(T_SIM7000G_LORA)

#include <cstddef>
#include <cstdint>

class CellularModem
{
  public:
    // Powers on the modem and waits for it to respond to AT commands. Call once at startup.
    bool begin();

    // Registers on the cellular network and establishes a data (GPRS/LTE) connection.
    // Returns false if not connected within timeoutMs.
    bool connect(uint32_t timeoutMs);

    // True if connect() succeeded and the connection hasn't been torn down since.
    bool isConnected() const;

    // Sends one HTTPS POST of body (as application/json) to url, with the given API key
    // sent as an "X-API-Key" header. Returns the HTTP status code, or -1 on transport failure
    // (no response, timeout, TLS failure) before any status code was received.
    int postJson(const char *url, const char *apiKey, const char *body, size_t bodyLen);

    // Disconnects the data session and powers the modem down to save current between
    // upload cycles.
    void powerOff();

  private:
    bool connected = false;
};

#endif
