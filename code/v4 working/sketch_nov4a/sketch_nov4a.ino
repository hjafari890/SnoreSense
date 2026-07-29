#include <driver/i2s.h>
#include <Wire.h>
#include <MPU6050.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// --- OLED ---
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// --- INMP441 pins ---
#define I2S_WS     25
#define I2S_SCK    26
#define I2S_SD     34   // rerouted to GPIO34
#define I2S_PORT   I2S_NUM_0
#define BUFFER_SIZE 1024

// --- Snore detection thresholds ---
#define VOLUME_THRESHOLD 30
#define BURST_COUNT_THRESHOLD 3
#define UPDATE_INTERVAL 3000  // 3 seconds

// --- MPU6050 ---
MPU6050 mpu;
int16_t ax, ay, az;

// --- Timing and averaging ---
long lastUpdate = 0;
long volumeSum = 0;
int volumeCount = 0;

void setup() {
  Serial.begin(115200);

  // --- OLED init ---
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("SSD1306 allocation failed");
    for (;;);
  }
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0,0);
  display.println("Sleep Monitor Init...");
  display.display();

  // --- I2S setup for microphone ---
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

  // --- MPU6050 setup ---
  Wire.begin();
  mpu.initialize();
  if (!mpu.testConnection()) {
    Serial.println("MPU6050 connection failed!");
  } else {
    Serial.println("MPU6050 ready.");
  }
}

void loop() {
  // --- Read microphone samples ---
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

  // Accumulate for averaging
  volumeSum += volume;
  volumeCount++;

  // --- Every 3 seconds, process data ---
  if (millis() - lastUpdate >= UPDATE_INTERVAL) {
    int avgVolume = volumeSum / max(1, volumeCount);

    // Snore detection
    static int burst_count = 0;
    String snoreStatus;
    if (avgVolume > VOLUME_THRESHOLD) {
      burst_count++;
    } else {
      burst_count = 0;
    }
    if (burst_count >= BURST_COUNT_THRESHOLD) {
      snoreStatus = "Snore!";
      burst_count = 0;
    } else {
      snoreStatus = "Quiet";
    }

    // --- Read MPU6050 orientation ---
    mpu.getAcceleration(&ax, &ay, &az);

    String position;
    if (abs(ax) < abs(az) && abs(ay) < abs(az)) {
      position = "Supine";
    } else if (ax > 5000) {
      position = "Left side";
    } else if (ax < -5000) {
      position = "Right side";
    } else {
      position = "Unknown";
    }

    // --- Room temperature (from MPU6050 sensor) ---
    float tempC = mpu.getTemperature() / 340.0 + 36.53;

    // --- Print to Serial ---
    Serial.print("Snore: "); Serial.print(snoreStatus);
    Serial.print(" | Position: "); Serial.print(position);
    Serial.print(" | Avg Volume: "); Serial.print(avgVolume);
    Serial.print(" | Temp: "); Serial.print(tempC, 1);
    Serial.println(" C");

    // --- Update OLED ---
    display.clearDisplay();
    display.setCursor(0,0);
    display.setTextSize(1);
    display.print("Pos: "); display.println(position);
    display.print("Temp: "); display.print(tempC,1); display.println(" C");

    display.print("Snore: "); display.println(snoreStatus);

    // Draw volume bar
    int barLength = map(avgVolume, 0, 100, 0, SCREEN_WIDTH-10);
    display.drawRect(0, 40, SCREEN_WIDTH-10, 10, SSD1306_WHITE);
    display.fillRect(0, 40, barLength, 10, SSD1306_WHITE);

    display.display();

    // Reset accumulators
    volumeSum = 0;
    volumeCount = 0;
    lastUpdate = millis();
  }
}