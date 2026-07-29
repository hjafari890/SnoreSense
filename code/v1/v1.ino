#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_GFX.h>
#include <I2S.h>   // ESP8266 I2S library

// --- OLED setup ---
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire);

// --- MPU6050 ---
Adafruit_MPU6050 mpu;
bool mpu_ok = false;

// --- Microphone (INMP441 via I2S) ---
#define I2S_WS   15   // L/R clock (word select)
#define I2S_SD   13   // Data
#define I2S_SCK  2    // Bit clock

int16_t micBuffer[256];   // buffer for samples
int micThreshold = 500;   // adjust experimentally
bool mic_ok = false;

void setup() {
  Serial.begin(115200);
  delay(200);

  // --- I2C bus ---
  Wire.begin(D2, D1); // SDA=D2 (GPIO4), SCL=D1 (GPIO5)

  // --- MPU6050 init ---
  if (mpu.begin()) {
    mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
    mpu_ok = true;
    Serial.println("MPU6050 OK");
  } else {
    Serial.println("MPU6050 not found!");
  }

  // --- OLED init ---
  if (display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(0, 0);
    display.println("System Init...");
    display.display();
    Serial.println("OLED OK");
  } else {
    Serial.println("OLED not found!");
  }

  // --- I2S init for INMP441 ---
  if (I2S.begin(I2S_PHILIPS_MODE, 16000, 32)) {
    pinMode(I2S_WS, SPECIAL);
    pinMode(I2S_SD, SPECIAL);
    pinMode(I2S_SCK, SPECIAL);
    mic_ok = true;
    Serial.println("Mic OK");
  } else {
    Serial.println("Mic init failed!");
  }

  delay(500);
}

void loop() {
  // --- Microphone read ---
  String snoreStatus = "N/A";
  if (mic_ok) {
    size_t bytesRead = I2S.read((char*)micBuffer, sizeof(micBuffer));
    int samples = bytesRead / sizeof(int16_t);
    long sum = 0;
    for (int i = 0; i < samples; i++) {
      sum += abs(micBuffer[i]);
    }
    int avgLevel = (samples > 0) ? sum / samples : 0;
    snoreStatus = (avgLevel > micThreshold) ? "Snoring!" : "Quiet";
  }

  // --- MPU6050 read ---
  String posture = "N/A";
  float temperature = 0;
  if (mpu_ok) {
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);

    if (a.acceleration.z > 7) posture = "Supine";
    else if (a.acceleration.z < -7) posture = "Stomach";
    else if (a.acceleration.x > 7) posture = "Left Side";
    else if (a.acceleration.x < -7) posture = "Right Side";
    else posture = "Unknown";

    temperature = temp.temperature;
  }

  // --- OLED output ---
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(0, 0);
  display.print("Status: ");
  display.println(snoreStatus);

  display.setCursor(0, 20);
  display.print("Position: ");
  display.println(posture);

  display.setCursor(0, 40);
  display.print("Temp: ");
  display.print(temperature, 1);
  display.println(" C");

  display.display();

  delay(300);
}