#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_GFX.h>
#include <driver/i2s.h>

// ===== OLED =====
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire);

// ===== MPU6050 =====
Adafruit_MPU6050 mpu;

// ===== INMP441 (I2S) pins =====
#define I2S_WS   15   // L/R clock
#define I2S_SD   32   // Data in
#define I2S_SCK  14   // Bit clock

// ===== Buffers / state =====
static int32_t micBuffer[256];
long noiseFloor = 0;
bool calibrated = false;
unsigned long calibStart = 0;
const unsigned long calibDuration = 5000; // ms

// ===== I2S setup for INMP441 =====
void setupI2S() {
  i2s_config_t i2s_config = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = 16000,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_I2S,
    .intr_alloc_flags = 0,
    .dma_buf_count = 4,
    .dma_buf_len = 256,
    .use_apll = false,
    .tx_desc_auto_clear = false,
    .fixed_mclk = 0
  };

  i2s_pin_config_t pin_config = {
    .bck_io_num = I2S_SCK,
    .ws_io_num = I2S_WS,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = I2S_SD
  };

  i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);
  i2s_set_pin(I2S_NUM_0, &pin_config);
}

void setup() {
  Serial.begin(115200);

  // I2C for OLED + MPU6050
  Wire.begin(18, 19);

  // OLED init
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("SSD1306 allocation failed");
    for(;;);
  }
  display.clearDisplay();

  // MPU6050 init
  if (!mpu.begin()) {
    Serial.println("Failed to find MPU6050 chip");
    while (1) { delay(10); }
  }
  mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
  mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);

  // Mic init
  setupI2S();
  calibStart = millis();
}

void loop() {
  // --- Read microphone peak ---
  int peakLevel = 0;
  size_t bytesRead = 0;
  i2s_read(I2S_NUM_0, micBuffer, sizeof(micBuffer), &bytesRead, portMAX_DELAY);
  int samples = (int)(bytesRead / sizeof(int32_t));
  for (int i = 0; i < samples; i++) {
    int val = abs(micBuffer[i] >> 14); // scale down
    if (val > peakLevel) peakLevel = val;
  }

  // --- Calibrate noise floor (first 5s) ---
  if (!calibrated) {
    if (millis() - calibStart < calibDuration) {
      noiseFloor = (noiseFloor * 9 + peakLevel) / 10;
    } else {
      calibrated = true;
      Serial.print("Calibration done. Noise floor = ");
      Serial.println(noiseFloor);
    }
  }

  // --- Snore detection ---
  String snoreStatus = "Calibrating...";
  if (calibrated) {
    int threshold = (int)((noiseFloor * 13) / 10); // 1.3x noise floor
    if (threshold < 30) threshold = 30;
    snoreStatus = (peakLevel > threshold) ? "Snoring!" : "Quiet";
  }

  // --- Read MPU6050 ---
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);

  // Determine posture
  String posture = "Unknown";
  if (a.acceleration.z > 7) posture = "Back";
  else if (a.acceleration.z < -7) posture = "Stomach";
  else if (a.acceleration.x > 7) posture = "Left Side";
  else if (a.acceleration.x < -7) posture = "Right Side";

  // Temperature
  float temperature = temp.temperature;

  // --- OLED output ---
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(0,0);
  display.print("Status: ");
  display.println(snoreStatus);

  display.setCursor(0,20);
  display.print("Position: ");
  display.println(posture);

  display.setCursor(0,40);
  display.print("Temp: ");
  display.print(temperature,1);
  display.println(" C");

  display.display();

  // --- Serial debug ---
  Serial.print("Peak: ");
  Serial.print(peakLevel);
  Serial.print(" | NoiseFloor: ");
  Serial.print(noiseFloor);
  Serial.print(" | Status: ");
  Serial.println(snoreStatus);

  delay(500);
}