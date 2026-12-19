// 使用MOSFET的电机输出控制
// 如果使用ESC，将pwmStop、pwmMin和pwmMax更改为适当的μs值，将pwmFrequency减小到400
// Motors output control using MOSFETs
// In case of using ESCs, change pwmStop, pwmMin and pwmMax to appropriate values in μs, decrease pwmFrequency (to 400)

#include "util.h"
#include "board_config.h"
#include <driver/gpio.h>

float motors[4]; // normalized motor thrusts in range [0..1]

// 电机引脚（对应 MOTOR_REAR_LEFT=0, MOTOR_REAR_RIGHT=1, MOTOR_FRONT_RIGHT=2, MOTOR_FRONT_LEFT=3）
int motorPins[4] = BOARD_MOTOR_PINS; // RL, RR, FR, FL

int pwmFrequency = 25000;
bool motorsOK = false;
static int attachedMotorPins[4] = {-1, -1, -1, -1};
bool motorTestActive = false;
int pwmResolution = 10;
int pwmStop = 0;
int pwmMin = 0;
int pwmMax = -1; // -1 表示纯占空比模式（接 MOSFET 直驱）；接 ESC 时设为实际 PWM 最大值（μs）

// Motors array indexes:
const int MOTOR_REAR_LEFT = 0;
const int MOTOR_REAR_RIGHT = 1;
const int MOTOR_FRONT_RIGHT = 2;
const int MOTOR_FRONT_LEFT = 3;

void setupMotors() {
	motorsOK = false;
	memset(motors, 0, sizeof(motors));
	for (int &pin : attachedMotorPins) {
		if (pin >= 0) { ledcDetach(pin); pinMode(pin, OUTPUT); digitalWrite(pin, LOW); pin = -1; }
	}
	if (pwmFrequency <= 0 || pwmResolution < 1 || pwmResolution > 14) return;
	for (int i = 0; i < 4; ++i) {
		if (!GPIO_IS_VALID_OUTPUT_GPIO(motorPins[i])) return;
		for (int j = 0; j < i; ++j) if (motorPins[i] == motorPins[j]) return;
	}
	for (int i = 0; i < 4; ++i) {
		pinMode(motorPins[i], OUTPUT);
		digitalWrite(motorPins[i], LOW);
	}
	for (int i = 0; i < 4; ++i) {
		if (!ledcAttach(motorPins[i], pwmFrequency, pwmResolution)) {
			print("Motor PWM initialization failed; arming inhibited\n");
			return;
		}
		attachedMotorPins[i] = motorPins[i];
		if (!ledcWrite(motorPins[i], 0)) return;
	}
	motorsOK = true;
	sendMotors();
}
 
int getDutyCycle(float value) {
	if (!isfinite(value)) value = 0;
	value = constrain(value, 0, 1);
	if (pwmMax >= 0) { // pwm 时间模式（接 ESC 用）
		float pwm = mapf(value, 0, 1, pwmMin, pwmMax);
		if (value == 0) pwm = pwmStop;
		float duty = mapf(pwm, 0, 1000000 / pwmFrequency, 0, (1 << pwmResolution) - 1);
		return round(duty);
	} else { // 纯占空比模式（接 MOSFET 直驱用）
		return round(value * ((1 << pwmResolution) - 1));
	}
}

void sendMotors() {
	for (int i = 0; i < 4; i++) {
		if (attachedMotorPins[i] < 0) continue;
		if (!ledcWrite(attachedMotorPins[i], getDutyCycle(motorsOK && (armed || motorTestActive) ? motors[i] : 0))) motorsOK = false;
	}
}

bool motorsActive() {
	return motors[0] != 0 || motors[1] != 0 || motors[2] != 0 || motors[3] != 0;
}

void testMotor(int n) {
	print("Testing motor %d\n", n);
	if (armed || !motorsOK || n < 0 || n >= 4) return;
	motorTestActive = true;
	motors[n] = 0.3f;
	delay(50); // ESP32 may need to wait until the end of the current cycle to change duty https://github.com/espressif/arduino-esp32/issues/5306
	sendMotors();
	pause(3);
	motors[n] = 0;
	motorTestActive = false;
	sendMotors();
	print("Done\n");
}
