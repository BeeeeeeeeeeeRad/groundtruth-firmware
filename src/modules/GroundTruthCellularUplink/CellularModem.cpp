#include "CellularModem.h"
#include "configuration.h"
#if defined(T_SIM7000G_LORA)

#define TINY_GSM_MODEM_SIM7000
#include <TinyGsmClient.h>
#include <SSLClient.h>

static HardwareSerial modemSerial(1);
static TinyGsm modem(modemSerial);
static TinyGsmClient gsmClient(modem);
static SSLClient sslClient(&gsmClient);

bool CellularModem::begin()
{
    pinMode(MODEM_PWRKEY, OUTPUT);
    pinMode(MODEM_FLIGHT, OUTPUT);
    digitalWrite(MODEM_FLIGHT, HIGH); // not in airplane mode
    digitalWrite(MODEM_PWRKEY, LOW);
    delay(1000);
    digitalWrite(MODEM_PWRKEY, HIGH);
    delay(1000);
    digitalWrite(MODEM_PWRKEY, LOW);

    modemSerial.begin(115200, SERIAL_8N1, MODEM_RX, MODEM_TX);
    delay(3000); // SIM7000G boot time after PWRKEY pulse

    LOG_INFO("GroundTruth: waiting for modem to respond to AT");
    if (!modem.testAT(10000)) {
        LOG_WARN("GroundTruth: modem did not respond to AT commands");
        return false;
    }

    LOG_INFO("GroundTruth: modem info: %s", modem.getModemInfo().c_str());
    return true;
}

bool CellularModem::connect(uint32_t timeoutMs)
{
    // Note on the timeout contract: only the network-registration phase below is actually
    // bounded by timeoutMs. TinyGsm::gprsConnect() takes no timeout parameter and runs for its
    // own internal fixed duration - total connect() runtime can exceed timeoutMs by that amount.
    // Acceptable here since this only runs once per 20-minute upload cycle and a slow connect
    // just delays that cycle rather than causing any other harm; not worth the complexity of
    // wrapping gprsConnect() in an interruptible timeout for this usage pattern.
    LOG_INFO("GroundTruth: waiting for network registration");
    if (!modem.waitForNetwork(timeoutMs)) {
        LOG_WARN("GroundTruth: no cellular network registration within %ums", timeoutMs);
        return false;
    }

    // APN left blank: SIM7000G auto-detects APN from the SIM on most US carriers (Cat-M1/NB-IoT).
    // If your carrier needs an explicit APN, pass it as modem.gprsConnect(apn, user, pass) here.
    if (!modem.gprsConnect("", "", "")) {
        LOG_WARN("GroundTruth: GPRS/LTE data connect failed");
        return false;
    }

    connected = true;
    LOG_INFO("GroundTruth: cellular data connected");
    return true;
}

bool CellularModem::isConnected() const
{
    return connected;
}

int CellularModem::postJson(const char *url, const char *apiKey, const char *body, size_t bodyLen)
{
    if (!connected)
        return -1;

    // Minimal manual HTTP/1.1 client over the TLS-wrapped GSM socket - avoids pulling in
    // TinyGSM's HttpClient add-on for a single POST call.
    String hostPort, path;
    const char *afterScheme = strstr(url, "://");
    const char *hostStart = afterScheme ? afterScheme + 3 : url;
    const char *pathStart = strchr(hostStart, '/');
    if (pathStart) {
        hostPort = String(hostStart).substring(0, pathStart - hostStart);
        path = String(pathStart);
    } else {
        hostPort = hostStart;
        path = "/";
    }

    // Split an optional ":port" suffix out of hostPort - without this, a URL like
    // "https://host:8443/path" would pass the literal string "host:8443" as the DNS hostname
    // (which fails to resolve) while still hardcoding port 443 below regardless of the URL.
    String host = hostPort;
    uint16_t port = 443;
    int colonIdx = hostPort.indexOf(':');
    if (colonIdx >= 0) {
        host = hostPort.substring(0, colonIdx);
        port = (uint16_t)hostPort.substring(colonIdx + 1).toInt();
    }

    if (!sslClient.connect(host.c_str(), port)) {
        LOG_WARN("GroundTruth: TLS connect to %s:%u failed", host.c_str(), port);
        sslClient.stop(); // no-op if the socket never opened, but cheap insurance against a
                           // partially-opened TCP connection lingering and exhausting the
                           // modem's limited concurrent-socket pool across repeated failures
        return -1;
    }

    sslClient.print(String("POST ") + path + " HTTP/1.1\r\n");
    sslClient.print(String("Host: ") + hostPort + "\r\n"); // includes ":port" when non-default, per HTTP spec
    sslClient.print(String("X-API-Key: ") + apiKey + "\r\n");
    sslClient.print("Content-Type: application/json\r\n");
    sslClient.print(String("Content-Length: ") + bodyLen + "\r\n");
    sslClient.print("Connection: close\r\n\r\n");
    sslClient.write((const uint8_t *)body, bodyLen);

    uint32_t start = millis();
    while (!sslClient.available() && millis() - start < 15000)
        delay(50);

    if (!sslClient.available()) {
        LOG_WARN("GroundTruth: no HTTP response within 15s");
        sslClient.stop();
        return -1;
    }

    String statusLine = sslClient.readStringUntil('\n');
    sslClient.stop();

    int firstSpace = statusLine.indexOf(' ');
    int secondSpace = statusLine.indexOf(' ', firstSpace + 1);
    if (firstSpace < 0 || secondSpace < 0)
        return -1;
    return statusLine.substring(firstSpace + 1, secondSpace).toInt();
}

void CellularModem::powerOff()
{
    if (connected) {
        modem.gprsDisconnect();
        connected = false;
    }
    modem.poweroff();
}

#endif
