// 时间相关函数
// Time related functions

float loopRate; // Hz

void step() {
	static uint32_t previous = micros();
	static uint64_t elapsed = 0;
	uint32_t now = micros();
	uint32_t delta = now - previous;
	previous = now;
	elapsed += delta;
	dt = delta * 0.000001f;
	t = elapsed * 0.000001;

	if (!(dt > 0)) {
		dt = 0; // assume dt to be zero on first step and on reset
	}

	computeLoopRate();
}

void computeLoopRate() {
	static float windowStart = 0;
	static uint32_t rate = 0;
	rate++;
	if (t - windowStart >= 1) { // 1 second window
		loopRate = rate;
		windowStart = t;
		rate = 0;
	}
}
