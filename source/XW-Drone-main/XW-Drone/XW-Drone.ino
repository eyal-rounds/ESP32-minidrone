// 主程序
// 源代码使用Arduino IDE 2.3.x以上版本编译，不支持老版本的1.8.19！
// 必须安装ESP32开发板核心库（即esp32 by Espressif Systems）和依赖（MAVLINK等）
// 开发板可选择ESP32 Dev Module或WeMOS D1 MINI ESP32

#include "vector.h"
#include "quaternion.h"
#include "util.h"
#include <esp_system.h>

#define WIFI_ENABLED 1
#if WIFI_ENABLED
#include <WiFi.h> // Types must be visible before Arduino-generated prototypes.
#endif
#define WEB_RC_ENABLED 1  // 启用Web遥控器

float t = NAN; // current step time, s
float dt; // time delta from previous step, s
float controlRoll, controlPitch, controlYaw, controlThrottle; // pilot's inputs, range [-1, 1]
float controlMode = NAN;
Vector gyro; // gyroscope data
Vector acc; // accelerometer data, m/s/s
Vector rates; // filtered angular rates, rad/s
Quaternion attitude; // estimated attitude
extern bool imuSampleValid;
bool landed; // are we landed and stationary

void setup() {
	Serial.begin(115200);
	print("Initializing firmware! Reset reason=%d\n", (int)esp_reset_reason());
	// Keep the SDK brownout protection enabled.
	setupParameters();
	setupLED();
	setupMotors();
	setLED(true);
#if WIFI_ENABLED
	setupWiFi();
#endif
#if WEB_RC_ENABLED
	setupWebRC();  // 初始化Web遥控器
#endif
	setupIMU();
	setupRC();
	setLED(false);
	print("Initialization complete!\n");
#if WEB_RC_ENABLED
	print("Web RC address: http://192.168.4.1:8080\n");
#endif
}

void loop() {
	readIMU();
	step();
	readRC();
#if WEB_RC_ENABLED
	readWebRC();  // 读取Web遥控器输入
	processConsoleCommandQueue(); // 将网页命令放到主循环执行，避免阻塞HTTP回调
#endif
	if (imuSampleValid) estimate();
	updateBatteryVoltage();
	control();
	sendMotors();
	handleInput();
#if WIFI_ENABLED
	processMavlink();
	processWiFiDiagnostics();
#endif
	logData();
	syncParameters();
	updateLED();
	// Let the idle task and network stack run even when IMU acquisition fails.
	if (!imuSampleValid) delay(1);
}
