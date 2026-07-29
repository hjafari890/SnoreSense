#include <driver/i2s.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
Adafruit_MPU6050 mpu;

// INMP441 pins
#define I2S_WS   25
#define I2S_SCK  26
#define I2S_SD   34
#define I2S_PORT I2S_NUM_0
#define BUFFER_SIZE 1024

// Detection settings
#define UPDATE_INTERVAL 2500   // 2.5 second updates
#define BASE_THRESHOLD 1400    // base threshold before filtering
#define FILTER_SIZE 5          // moving average window size

long lastUpdate = 0;
long volumeSum = 0;
int volumeCount = 0;

// Moving average buffer
int thresholdBuffer[FILTER_SIZE];
int bufferIndex = 0;
bool bufferFilled = false;

int movingAverageThreshold(int newValue) {
  thresholdBuffer[bufferIndex] = newValue;
  bufferIndex = (bufferIndex + 1) % FILTER_SIZE;
  if (bufferIndex == 0) bufferFilled = true;

  int sum = 0;
  int count = bufferFilled ? FILTER_SIZE : bufferIndex;
  for (int i = 0; i < count; i++) sum += thresholdBuffer[i];
  return sum / count;
}

void setup() {
  Serial.begin(115200);

  // OLED init
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("SSD1306 failed");
    for (;;);
  }
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0,0);
  display.println("Snore Monitor Init...");
  display.display();

  // MPU6050 init
  if (!mpu.begin()) {
    Serial.println("MPU6050 not found");
    while (1);
  }
  mpu.setAccelerometerRange(MPU6050_RANGE_2_G);
  mpu.setGyroRange(MPU6050_RANGE_250_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_5_HZ);

  // I2S config
  const i2s_config_t i2s_config = {
    .mode = i2s_mode_t(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = 16000,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 4,
    .dma_buf_len = BUFFER_SIZE,
    .use_apll = false,
    .tx_desc_auto_clear = false,
    .fixed_mclk = 0
  };

  const i2s_pin_config_t pin_config = {
    .bck_io_num = I2S_SCK,
    .ws_io_num = I2S_WS,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = I2S_SD
  };

  i2s_driver_install(I2S_PORT, &i2s_config, 0, NULL);
  i2s_set_pin(I2S_PORT, &pin_config);
}

void loop() {
  // --- Microphone ---
  int32_t samples[BUFFER_SIZE];
  size_t bytes_read;
  i2s_read(I2S_PORT, &samples, sizeof(samples), &bytes_read, portMAX_DELAY);

  int sample_count = bytes_read / sizeof(int32_t);
  double sum_squares = 0;

  for (int i = 0; i < sample_count; i++) {
    float sample = samples[i] / 100000.0;
    sum_squares += sample * sample;
  }

  float rms = sqrt(sum_squares / sample_count);
  int volume = (int)(rms * 100);

  volumeSum += volume;
  volumeCount++;

  // --- Every 2.5 seconds ---
  if (millis() - lastUpdate >= UPDATE_INTERVAL) {
    int avgVolume = volumeSum / max(1, volumeCount);

    // Apply moving average filter to threshold
    int filteredThreshold = movingAverageThreshold(BASE_THRESHOLD);

    String status = (avgVolume > filteredThreshold) ? "Snore" : "Quiet";

    // --- MPU6050 data ---
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);

    String position;
    if (a.acceleration.x > 7) position = "Right side";
    else if (a.acceleration.x < -7) position = "Left side";
    else if (a.acceleration.z > 7) position = "Supine";
    else if (a.acceleration.z < -7) position = "Back";   // stomach sleeping
    else position = "Unknown";

    float roomTemp = temp.temperature; // °C

    // --- Serial output ---
    Serial.print("AvgVol: "); Serial.print(avgVolume);
    Serial.print(" | Thresh: "); Serial.print(filteredThreshold);
    Serial.print(" | Status: "); Serial.print(status);
    Serial.print(" | Pos: "); Serial.print(position);
    Serial.print(" | Temp: "); Serial.println(roomTemp);

    // --- OLED output ---
    display.clearDisplay();
    display.setCursor(0,0);
    display.print("Status: "); display.println(status);
    display.print("AvgVol: "); display.println(avgVolume);
    display.print("Thresh: "); display.println(filteredThreshold);
    display.print("Pos: "); display.println(position);
    display.print("Temp: "); display.print(roomTemp); display.println(" C");
    display.display();

    // Reset
    volumeSum = 0;
    volumeCount = 0;
    lastUpdate = millis();
  }
}
