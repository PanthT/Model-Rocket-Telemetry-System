constexpr uint8_t transmitterDataPin = 4;
constexpr unsigned long pulseDurationMs = 100;
constexpr unsigned long pulseGapMs = 300;

void setup() {
  digitalWrite(transmitterDataPin, LOW);
  pinMode(transmitterDataPin, OUTPUT);

  Serial.begin(9600);
  Serial.println(F("Transmitter output ready on D4. RF connection unverified."));
  Serial.println(F("Send b to transmit three short test pulses."));
}

void loop() {
  if (Serial.read() != 'b') {
    return;
  }

  for (uint8_t pulse = 0; pulse < 3; ++pulse) {
    digitalWrite(transmitterDataPin, HIGH);
    delay(pulseDurationMs);
    digitalWrite(transmitterDataPin, LOW);
    delay(pulseGapMs);
  }

  Serial.println(F("Test burst complete."));
}
