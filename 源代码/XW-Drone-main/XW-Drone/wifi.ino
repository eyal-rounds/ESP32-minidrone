// Wi-Fi功能支持

#if WIFI_ENABLED

#include <WiFi.h>
#include <WiFiAP.h>
#include <WiFiUdp.h>
#include "Preferences.h"
#include <atomic>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

extern Preferences storage; // 复用主存储

const int W_DISABLED = 0, W_AP = 1, W_STA = 2;
int wifiMode = W_AP;
int udpLocalPort = 14550;
int udpRemotePort = 14550;
IPAddress udpRemoteIP = "255.255.255.255";

WiFiUDP udp;
static std::atomic<unsigned> apJoins{0}, apLeaves{0}, staLeaves{0}, lastDisconnectReason{0};
static bool wifiStarted = false;

// Bounded static queue: the network callback never prints, blocks, or allocates.
struct WiFiLogEvent {
	uint64_t uptimeMs;
	arduino_event_id_t event;
	unsigned reason;
	unsigned heap;
	unsigned minHeap;
};
static constexpr unsigned WIFI_LOG_DEPTH = 16;
static StaticQueue_t wifiLogQueueStorage;
alignas(WiFiLogEvent) static uint8_t wifiLogBytes[WIFI_LOG_DEPTH * sizeof(WiFiLogEvent)];
static QueueHandle_t wifiLogQueue = nullptr;
static std::atomic<unsigned> wifiLogDropped{0};

void onDroneWiFiEvent(arduino_event_id_t event, arduino_event_info_t info) {
	unsigned reason = 0;
	switch (event) {
	case ARDUINO_EVENT_WIFI_AP_STACONNECTED: ++apJoins; break;
	case ARDUINO_EVENT_WIFI_AP_STADISCONNECTED:
		++apLeaves; reason = info.wifi_ap_stadisconnected.reason; lastDisconnectReason = reason; break;
	case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
		++staLeaves; reason = info.wifi_sta_disconnected.reason; lastDisconnectReason = reason; break;
	case ARDUINO_EVENT_WIFI_AP_START:
	case ARDUINO_EVENT_WIFI_AP_STOP:
	case ARDUINO_EVENT_WIFI_STA_START:
	case ARDUINO_EVENT_WIFI_STA_STOP:
	case ARDUINO_EVENT_WIFI_STA_CONNECTED:
	case ARDUINO_EVENT_WIFI_STA_GOT_IP:
	case ARDUINO_EVENT_WIFI_STA_LOST_IP:
		break;
	default: return;
	}
	WiFiLogEvent entry = {uint64_t(esp_timer_get_time()) / 1000, event, reason,
		ESP.getFreeHeap(), ESP.getMinFreeHeap()};
	if (!wifiLogQueue || xQueueSend(wifiLogQueue, &entry, 0) != pdTRUE) ++wifiLogDropped;
}

// Drain only one entry per invocation; serial output is best effort. Never wait
// for the UART/USB TX buffer, and never send diagnostic lines over Wi-Fi.
void processWiFiDiagnostics() {
	if (!wifiLogQueue) return;
	WiFiLogEvent entry;
	if (xQueuePeek(wifiLogQueue, &entry, 0) == pdTRUE) {
		const char *name = "UNKNOWN";
		switch (entry.event) {
		case ARDUINO_EVENT_WIFI_AP_START: name = "AP_START"; break;
		case ARDUINO_EVENT_WIFI_AP_STOP: name = "AP_STOP"; break;
		case ARDUINO_EVENT_WIFI_AP_STACONNECTED: name = "AP_CLIENT_JOIN"; break;
		case ARDUINO_EVENT_WIFI_AP_STADISCONNECTED: name = "AP_CLIENT_LEAVE"; break;
		case ARDUINO_EVENT_WIFI_STA_START: name = "STA_START"; break;
		case ARDUINO_EVENT_WIFI_STA_STOP: name = "STA_STOP"; break;
		case ARDUINO_EVENT_WIFI_STA_CONNECTED: name = "STA_CONNECTED"; break;
		case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: name = "STA_DISCONNECTED"; break;
		case ARDUINO_EVENT_WIFI_STA_GOT_IP: name = "STA_GOT_IP"; break;
		case ARDUINO_EVENT_WIFI_STA_LOST_IP: name = "STA_LOST_IP"; break;
		default: break;
		}
		char line[128];
		int n = snprintf(line, sizeof(line), "[WIFI %llums] %s reason=%u heap=%u min=%u\n",
			(unsigned long long)entry.uptimeMs, name, entry.reason, entry.heap, entry.minHeap);
		if (n > 0 && n < int(sizeof(line))) {
			// Some UART drivers have only 127 bytes of TX space; this compact
			// record fits without requiring a bigger transmit buffer.
			if (Serial.availableForWrite() < n) return;
			Serial.write((const uint8_t*)line, n);
		}
		xQueueReceive(wifiLogQueue, &entry, 0);
		return;
	}
	unsigned dropped = wifiLogDropped.load();
	static unsigned reported = 0;
	if (dropped != reported) {
		char line[64];
		int n = snprintf(line, sizeof(line), "[WIFI] dropped event records=%u (total)\n", dropped);
		if (n > 0 && n < int(sizeof(line)) && Serial.availableForWrite() >= n) {
			Serial.write((const uint8_t*)line, n);
			reported = dropped;
		}
	}
}

void setupWiFi() {
	print("Setup Wi-Fi\n");
	wifiLogQueue = xQueueCreateStatic(WIFI_LOG_DEPTH, sizeof(WiFiLogEvent), wifiLogBytes, &wifiLogQueueStorage);
	WiFi.onEvent(onDroneWiFiEvent);
	if (wifiMode == W_AP) {
		WiFi.mode(WIFI_AP);
		wifiStarted = WiFi.softAP(
			storage.getString("WIFI_AP_SSID", "XW_Drone_WiFi").c_str(),
			storage.getString("WIFI_AP_PASS", "12345678").c_str()
		);
	} else if (wifiMode == W_STA) {
		WiFi.mode(WIFI_STA);
		WiFi.setAutoReconnect(true);
		WiFi.begin(
			storage.getString("WIFI_STA_SSID", "").c_str(),
			storage.getString("WIFI_STA_PASS", "").c_str()
		);
		wifiStarted = true;
	} else {
		WiFi.mode(WIFI_OFF);
		return;
	}
	if (!wifiStarted) { print("Wi-Fi AP startup failed\n"); return; }
	if (!WiFi.setSleep(false)) print("Wi-Fi power-save configuration failed\n");
	if (!udp.begin(udpLocalPort)) print("MAVLink UDP bind failed\n");
}

void sendWiFi(const uint8_t *buf, int len) {
	if (WiFi.softAPgetStationNum() == 0 && !WiFi.isConnected()) return;
	udp.beginPacket(udpRemoteIP, udpRemotePort);
	udp.write(buf, len);
	udp.endPacket();
}

int receiveWiFi(uint8_t *buf, int len) {
	if (udp.parsePacket() <= 0) return 0;
	if (udp.remoteIP()) udpRemoteIP = udp.remoteIP();
	int n = udp.read(buf, len);
	return n > 0 ? n : 0;
}

void printWiFiInfo() {
	print("Wi-Fi events: AP joins=%u leaves=%u STA disconnects=%u last reason=%u\n", apJoins.load(), apLeaves.load(), staLeaves.load(), lastDisconnectReason.load());
	print("Wi-Fi dropped serial event records=%u\n", wifiLogDropped.load());
	print("Reset reason=%d free heap=%u minimum heap=%u\n", (int)esp_reset_reason(), ESP.getFreeHeap(), ESP.getMinFreeHeap());
	if (WiFi.getMode() == WIFI_MODE_AP) {
		print("Mode: Access Point (AP)\n");
		print("MAC: %s\n", WiFi.softAPmacAddress().c_str());
		print("SSID: %s\n", WiFi.softAPSSID().c_str());
		print("Password: ***\n");
		print("Clients: %d\n", WiFi.softAPgetStationNum());
		print("IP: %s\n", WiFi.softAPIP().toString().c_str());
	} else if (WiFi.getMode() == WIFI_MODE_STA) {
		print("Mode: Client (STA)\n");
		print("Connected: %d\n", WiFi.isConnected());
		print("MAC: %s\n", WiFi.macAddress().c_str());
		print("SSID: %s\n", WiFi.SSID().c_str());
		print("Password: ***\n");
		print("IP: %s\n", WiFi.localIP().toString().c_str());
	} else {
		print("Mode: Disabled\n");
		return;
	}
	print("Remote IP: %s\n", udpRemoteIP.toString().c_str());
	print("MAVLink connected: %d\n", mavlinkConnected);
}

void configWiFi(bool ap, const char *ssid, const char *password) {
	if (ap) {
		storage.putString("WIFI_AP_SSID", ssid);
		storage.putString("WIFI_AP_PASS", password);
	} else {
		storage.putString("WIFI_STA_SSID", ssid);
		storage.putString("WIFI_STA_PASS", password);
	}
	print("✓ Reboot to apply new settings\n");
}

#endif
