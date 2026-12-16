const int TEMP_PIN = A1;
const int FLAME_PIN = 2;
const int TRIG_PIN = 9;
const int ECHO_PIN = 10;
const float WARNING_TEMP = 35.0;
const float DANGER_TEMP = 45.0;
const float BLOCKED_DISTANCE_CM = 30.0;
float readTemperatureC() {
  int raw = analogRead(TEMP_PIN);
  float voltage = raw * (5.0 / 1023.0);
  return voltage * 100.0;
}
float readDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(3);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 30000UL);
  if (duration == 0) return -1.0;
  return duration * 0.0343 / 2.0;
}
const char* temperatureStatus(float tempC) {
  if (tempC >= DANGER_TEMP) return "DANGER";
  if (tempC >= WARNING_TEMP) return "WARNING";
  return "NORMAL";
}
void setup() {
  Serial.begin(9600);
  pinMode(FLAME_PIN, INPUT);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
}

void loop() {
  float tempC = readTemperatureC();
  float distanceCm = readDistanceCm();
  int flameValue = digitalRead(FLAME_PIN);
  if (tempC < -10.0 || tempC > 125.0) {
    Serial.println("TP-02,ERROR,INVALID");
  } else {
    Serial.print("TP-02,");
    Serial.print(temperatureStatus(tempC));
    Serial.print(",");
    Serial.print(tempC, 1);
    Serial.println("C");
  }
  if (flameValue == HIGH) {
    Serial.println("FL-02,DANGER,DETECTED");
  } else {
    Serial.println("FL-02,NORMAL,CLEAR");
  }

  if (distanceCm < 0.0 || distanceCm > 400.0) {
    Serial.println("US-02,ERROR,NO_ECHO");
  } else {
    const char* distanceStatus = (distanceCm <= BLOCKED_DISTANCE_CM) ? "WARNING" : "NORMAL";
    Serial.print("US-02,");
    Serial.print(distanceStatus);
    Serial.print(",");
    Serial.print(distanceCm, 1);
    Serial.println("cm");
  }
  delay(1000);
}
