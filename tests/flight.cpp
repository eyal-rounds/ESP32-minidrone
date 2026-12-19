#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <string>
#include <map>
using std::abs;
using std::isfinite;
using std::isnan;
using std::isinf;
using std::min;
using std::max;
using String = std::string;
constexpr double PI = 3.141592653589793;
#define radians(x) ((x) * PI / 180.0)
#define OUTPUT 1
#define LOW 0
#define WEB_RC_ENABLED 0
struct Print { template<class T> size_t print(T, int = 0) { return 0; } };
struct Printable { virtual size_t printTo(Print&) const = 0; };
template<class T, class A, class B> T constrain(T x,A lo,B hi) { return x < lo ? lo : x > hi ? hi : x; }
// Only needed by util.h's unused Arduino String helper.
class ArduinoString {
public:
 void trim() {}
 size_t length() const { return 0; }
 void toCharArray(char* s,size_t n) { if(n) *s=0; }
 ArduinoString& operator=(const char*) { return *this; }
};
#define String ArduinoString
#include "vector.h"
#include "quaternion.h"
float t=0, dt=0, controlTime=0;
float controlRoll=0,controlPitch=0,controlYaw=0,controlThrottle=0,controlMode=NAN;
Vector gyro,acc,rates;
Quaternion attitude;
bool landed=false,imuOK=true,imuSampleValid=true,maintenanceActive=false;
static uint32_t clockUs=0;
static int adcMv=0, adcReads=0, attachFail=-1;
static std::map<int,int> pwm;
uint32_t micros(){return clockUs;}
unsigned long millis(){return clockUs/1000;}
int analogReadMilliVolts(int){++adcReads;return adcMv;}
void pinMode(int,int){}
void digitalWrite(int pin,int v){pwm[pin]=v;}
bool ledcAttach(int pin,int,int){return pin!=attachFail;}
bool ledcDetach(int pin){pwm.erase(pin);return true;}
bool ledcWrite(int pin,int duty){pwm[pin]=duty;return true;}
void delay(unsigned long ms){clockUs+=ms*1000;}
void pause(float){}
void print(const char*, ...){}
void sendMotors(); bool motorsActive(); void computeLoopRate();
float readBatteryVoltage(); void applyGyro(); void applyAcc();
void failsafe(); void interpretControls(); void controlAttitude(); void controlRates(); void controlTorque();
void rcLossFailsafe(); void autoFailsafe(); void invertedFailsafe(); void batteryFailsafe(); void descend();
extern bool armed; extern float rcLossTimeout;
#include "battery.ino"
#include "motors.ino"
#include "estimate.ino"
#include "control.ino"
#include "safety.ino"
#include "time.ino"
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); std::exit(1); } } while(0)
void stopped(){for(int pin:motorPins) CHECK(pwm[pin]==0);}
int main(){
 setupMotors(); CHECK(motorsOK); stopped();
 t=1; adcMv=3000; updateBatteryVoltage(); CHECK(adcReads==16); CHECK(std::abs(batteryVoltage-3.90909f)<0.002f);
 controlTime=t; CHECK(requestArm()); disarmFlight(); stopped();
 adcMv=2500; t=2; updateBatteryVoltage(); controlTime=t; CHECK(!requestArm());
 adcMv=3100; t=3; updateBatteryVoltage(); controlTime=t;
 imuOK=false; CHECK(!requestArm()); imuOK=true;
 imuSampleValid=false; CHECK(!requestArm()); imuSampleValid=true;
 controlThrottle=0.5; CHECK(!requestArm()); controlThrottle=0;
 maintenanceActive=true; CHECK(!requestArm()); maintenanceActive=false;
 controlTime=0; CHECK(!requestArm()); controlTime=t;
 attachFail=motorPins[2]; setupMotors(); CHECK(!motorsOK); CHECK(!requestArm());
 attachFail=-1; setupMotors(); CHECK(requestArm());
 for(float &v:motors)v=0.5; sendMotors(); CHECK(pwm[motorPins[0]]>0);
 imuSampleValid=false; control(); CHECK(!armed); stopped(); imuSampleValid=true;
 controlTime=t; CHECK(requestArm()); torqueTarget.invalidate(); controlTorque(); CHECK(!armed); stopped();
 // Actual estimator with synthetic stationary gravity and angular rate.
 gyro=Vector(); acc=Vector(0,0,ONE_G); attitude=Quaternion(); dt=0.001f;
 for(int i=0;i<100;i++) estimate();
 CHECK(landed); CHECK(std::abs(attitude.norm()-1)<0.001f);
 // Runtime timer rollover: initialize just before wrap, then advance 1 ms.
 clockUs=0xffffff00u; step(); clockUs+=1000; step(); CHECK(std::abs(dt-0.001f)<0.00001f);
 std::puts("PASS: ADC, arming, IMU fault, PWM failure, invalid torque, estimator, timer rollover");
}
