// 陀螺仪加速度计相关设置
// Work with the IMU sensor

#include <SPI.h>
#include <FlixPeriph.h>
#include "vector.h"
#include "lpf.h"
#include "util.h"
#include "board_config.h"

MPU9250 imu(SPI, BOARD_SPI_CS);
bool imuOK = false;
bool imuSampleValid = false;
Vector calibrationMin, calibrationMax;
bool calibrationOK = false;

// Poll the actual data-ready bit with a deadline; the library's waitForData
// can block indefinitely and discards the driver's read result.
bool readIMUSample() {
	if (!imuOK) return false;
	uint32_t start = micros();
	while (!imu.read()) {
		if (uint32_t(micros() - start) >= 10000) {
			imuOK = imuSampleValid = false;
			return false;
		}
		delayMicroseconds(50);
	}
	return true;
}

// IMU 安装方向（欧拉角，单位 rad）。默认值 (0, 0, -PI/2) 对应本 PCB 的安装方式：
// 芯片正面朝上，X 丝印→飞行器右侧，Y 丝印→飞行器前方 → 转换公式 Vector(data.y, -data.x, data.z)
// 如需适配其他安装方向，修改此值并执行 `preset` 重置参数存储。
Vector imuRotation(0, 0, -PI / 2);

Vector accBias;
Vector accScale(1, 1, 1);
Vector gyroBias;
LowPassFilter<Vector> gyroBiasFilter(0.001); // 陀螺仪偏置低通估计滤波器

void setupIMU() {
	print("Setup IMU\n");
	SPI.begin(BOARD_SPI_SCK, BOARD_SPI_MISO, BOARD_SPI_MOSI, BOARD_SPI_CS);
	imuOK = imu.begin();
	if (imuOK) configureIMU();
	if (!imuOK) print("IMU initialization failed; arming inhibited\n");
}

void configureIMU() {
	imuOK = imuOK && imu.setAccelRange(imu.ACCEL_RANGE_4G)
		&& imu.setGyroRange(imu.GYRO_RANGE_2000DPS)
		&& imu.setDLPF(imu.DLPF_MAX)
		&& imu.setRate(imu.RATE_1KHZ_APPROX);
	imuSampleValid = false;
}

void readIMU() {
	imuSampleValid = false;
	if (!readIMUSample()) return;
	imu.getGyro(gyro.x, gyro.y, gyro.z);
	imu.getAccel(acc.x, acc.y, acc.z);
	calibrateGyroOnce();
	// apply scale and bias
	acc = (acc - accBias) / accScale;
	gyro = gyro - gyroBias;
	// rotate to body frame using imuRotation Euler angles
	static Vector previous(NAN, NAN, NAN);
	static Quaternion rotation;
	if (previous != imuRotation) {
		rotation = Quaternion::fromEuler(imuRotation).inversed();
		previous = imuRotation;
	}
	acc = Quaternion::rotateVector(acc, rotation);
	gyro = Quaternion::rotateVector(gyro, rotation);
	imuSampleValid = acc.valid() && gyro.valid();
	if (!imuSampleValid) imuOK = false;
}

void calibrateGyroOnce() {
	static Delay landedDelay(2);
	if (!landedDelay.update(landed)) return; // calibrate only if definitely stationary

	gyroBias = gyroBiasFilter.update(gyro);
}

void calibrateAccel() {
	if (armed || !imuOK) return;
	calibrationMin = Vector(INFINITY, INFINITY, INFINITY);
	calibrationMax = Vector(-INFINITY, -INFINITY, -INFINITY);
	calibrationOK = true;
	print("Calibrating gyro and accelerometer\n");
	if (!imu.setAccelRange(imu.ACCEL_RANGE_2G)) { imuOK = false; return; } // the most sensitive mode

	print("1/6 Place level: nose forward, bottom down on a flat surface. Ensure it is level. Hold still; calibration starts in 8 seconds.\n");
	pause(8);
	calibrateAccelOnce();
	print("Level calibration complete. Continue.\n");
	pause(1);
	print("2/6 Nose up: point the nose upward, tail resting on the support, perpendicular to the ground. Hold still; calibration starts in 8 seconds.\n");
	pause(8);
	calibrateAccelOnce();
	print("Nose-up calibration complete. Continue.\n");
	pause(1);
	print("3/6 Nose down: rest the nose on the support, tail upward, perpendicular to the ground. Hold still; calibration starts in 8 seconds.\n");
	pause(8);
	calibrateAccelOnce();
	print("Nose-down calibration complete. Continue.\n");
	pause(1);
	print("4/6 Right side down: nose forward, right side resting on the support, left arm up, perpendicular to the ground. Hold still; calibration starts in 8 seconds.\n");
	pause(8);
	calibrateAccelOnce();
	print("Right-side-down calibration complete. Continue.\n");
	pause(1);
	print("5/6 Left side down: nose forward, left side resting on the support, right arm up, perpendicular to the ground. Hold still; calibration starts in 8 seconds.\n");
	pause(8);
	calibrateAccelOnce();
	print("Left-side-down calibration complete. Continue.\n");
	pause(1);
	print("6/6 Invert: nose forward, top down, bottom up, completely level. Hold still; calibration starts in 8 seconds.\n");
	pause(8);
	calibrateAccelOnce();

	Vector scale = (calibrationMax - calibrationMin) / 2 / ONE_G;
	Vector bias = (calibrationMax + calibrationMin) / 2;
	configureIMU();
	if (calibrationOK && imuOK && scale.valid() && bias.valid() &&
		scale.x > 0.5f && scale.x < 1.5f && scale.y > 0.5f && scale.y < 1.5f && scale.z > 0.5f && scale.z < 1.5f) {
		accScale = scale;
		accBias = bias;
		print("Calibration complete\n");
	} else print("Calibration failed; previous values retained\n");
	printIMUCalibration();
}

void calibrateAccelOnce() {
	const int samples = 1000;
	if (!calibrationOK) return;
	Vector &accMax = calibrationMax, &accMin = calibrationMin;

	// Compute the average of the accelerometer readings
	acc = Vector(0, 0, 0);
	for (int i = 0; i < samples; i++) {
		if (!readIMUSample()) { calibrationOK = false; return; }
		if (i % 10 == 0) delay(1);
		Vector sample;
		imu.getAccel(sample.x, sample.y, sample.z);
		acc = acc + sample;
	}
	acc = acc / samples;

	// Update the maximum and minimum values
	if (acc.x > accMax.x) accMax.x = acc.x;
	if (acc.y > accMax.y) accMax.y = acc.y;
	if (acc.z > accMax.z) accMax.z = acc.z;
	if (acc.x < accMin.x) accMin.x = acc.x;
	if (acc.y < accMin.y) accMin.y = acc.y;
	if (acc.z < accMin.z) accMin.z = acc.z;
	// Compute scale and bias
	// Commit only after all six orientations succeed.
}

void printIMUCalibration() {
	print("gyro bias: %f %f %f\n", gyroBias.x, gyroBias.y, gyroBias.z);
	print("accel bias: %f %f %f\n", accBias.x, accBias.y, accBias.z);
	print("accel scale: %f %f %f\n", accScale.x, accScale.y, accScale.z);
}

void printIMUInfo() {
	imu.status() ? print("status: ERROR %d\n", imu.status()) : print("status: OK\n");
	print("model: %s\n", imu.getModel());
	print("who am I: 0x%02X\n", imu.whoAmI());
	print("rate: %.0f\n", loopRate);
	print("gyro: %f %f %f\n", gyro.x, gyro.y, gyro.z);
	print("acc: %f %f %f\n", acc.x, acc.y, acc.z);
	if (!readIMUSample()) return;
	Vector rawGyro, rawAcc;
	imu.getGyro(rawGyro.x, rawGyro.y, rawGyro.z);
	imu.getAccel(rawAcc.x, rawAcc.y, rawAcc.z);
	print("raw gyro: %f %f %f\n", rawGyro.x, rawGyro.y, rawGyro.z);
	print("raw acc: %f %f %f\n", rawAcc.x, rawAcc.y, rawAcc.z);
}
