// Arduino Nano + BMP085/BMP180. Install Adafruit BMP085 Library.
// SDA -> A4, SCL -> A5. Use power/logic levels supported by your breakout.
// Serial Monitor: 115200 baud. Keep stationary during startup calibration.
// Outputs measurements only. No deployment or flight-control outputs.
#include <Wire.h>
#include <Adafruit_BMP085.h>
#include <math.h>

Adafruit_BMP085 bmp;
const unsigned long SAMPLE_INTERVAL_MS = 100;  // Nominal 10 Hz
const uint8_t CALIBRATION_SAMPLES = 50;
const float FILTER_TIME_CONSTANT_S = 0.4f;

float padPressurePa = 0;
float filteredAltitudeM = 0;
float maximumAltitudeM = 0;
unsigned long startMs;
unsigned long previousSampleMs;
bool havePreviousSample = false;

bool validReading(float temperatureC, int32_t pressurePa) {
  return isfinite(temperatureC) && temperatureC >= -40 &&
         temperatureC <= 85 && pressurePa >= 30000 && pressurePa <= 110000;
}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  Wire.setWireTimeout(25000, true);

  if (!bmp.begin(BMP085_STANDARD)) {
    Serial.println(F("# ERROR: BMP085/BMP180 not detected. Check power, wiring, solder joints and sensor model."));
    while (true) { delay(1000); }
  }

  Serial.println(F("# Keep sensor stationary. Calibrating launch-pad pressure for about 5 seconds."));
  double pressureSum = 0;
  for (uint8_t i = 0; i < CALIBRATION_SAMPLES; i++) {
    Wire.clearWireTimeoutFlag();
    float temperatureC = bmp.readTemperature();
    int32_t pressurePa = bmp.readPressure();
    if (Wire.getWireTimeoutFlag() || !validReading(temperatureC, pressurePa)) {
      Serial.println(F("# ERROR: Calibration failed. Check connections, then reset."));
      while (true) { delay(1000); }
    }
    pressureSum += pressurePa;
    delay(100);
  }
  padPressurePa = pressureSum / CALIBRATION_SAMPLES;
  Serial.print(F("# pad_pressure_pa="));
  Serial.println(padPressurePa, 1);
  Serial.println(F("time_ms,temperature_c,pressure_pa,relative_altitude_m,filtered_altitude_m,vertical_speed_mps,max_filtered_altitude_m"));
  startMs = millis();
  previousSampleMs = startMs;
}

void loop() {
  if (millis() - startMs >= 30000UL) {
    return;
  }
  Wire.clearWireTimeoutFlag();
  float temperatureC = bmp.readTemperature();
  int32_t pressurePa = bmp.readPressure();
  unsigned long sampleMs = millis();

  if (Wire.getWireTimeoutFlag() || !validReading(temperatureC, pressurePa)) {
    Serial.println(F("# ERROR: Invalid sample or I2C timeout."));
    havePreviousSample = false;
    previousSampleMs = sampleMs;
    return;
  }

  // Standard-atmosphere estimate relative to startup pressure, not sea level.
  float altitudeM = 44330.0f *
                    (1.0f - powf(pressurePa / padPressurePa, 0.1903f));
  float verticalSpeedMps = 0;
  if (havePreviousSample) {
    float dt = (sampleMs - previousSampleMs) / 1000.0f;
    float alpha = dt / (FILTER_TIME_CONSTANT_S + dt);
    float previousAltitudeM = filteredAltitudeM;
    filteredAltitudeM += alpha * (altitudeM - filteredAltitudeM);
    verticalSpeedMps = (filteredAltitudeM - previousAltitudeM) / dt;
  } else {
    filteredAltitudeM = altitudeM;
    havePreviousSample = true;
  }
  previousSampleMs = sampleMs;
  maximumAltitudeM = max(maximumAltitudeM, filteredAltitudeM);

  Serial.print(sampleMs - startMs);
  Serial.print(','); Serial.print(temperatureC, 2);
  Serial.print(','); Serial.print(pressurePa);
  Serial.print(','); Serial.print(altitudeM, 2);
  Serial.print(','); Serial.print(filteredAltitudeM, 2);
  Serial.print(','); Serial.print(verticalSpeedMps, 2);
  Serial.print(','); Serial.println(maximumAltitudeM, 2);
}
