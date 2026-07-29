#include <driver/i2s.h>
#include <arduinoFFT.h>
#include <Wire.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_MPU6050.h>
#include <esp_task_wdt.h>

// --- WiFi & ThingSpeak ---
const char* ssid     = "Hesam Jafari";
const char* password = "90009000";
String apiKey        = "8KBSXCIJ1KBCNS6A";
String tsURL         = "http://api.thingspeak.com/update";

// --- SETTINGS ---
#define MIN_MAGNITUDE 800      
#define SNORE_LOW_HZ  50       
#define SNORE_HIGH_HZ 450      
#define DISPLAY_DELAY_MS 400   
#define CLOUD_UPDATE_MS 20000  
#define WINDOW_SIZE 10         

// --- Hardware ---
#define SAMPLES 128
#define SAMPLING_FREQ 8000
double vReal[SAMPLES], vImag[SAMPLES];
ArduinoFFT<double> FFT = ArduinoFFT<double>(vReal, vImag, SAMPLES, SAMPLING_FREQ);

Adafruit_SSD1306 display(128, 64, &Wire, -1);
Adafruit_MPU6050 mpu;

double magHistory[WINDOW_SIZE];
int bufferIndex = 0;
unsigned long lastDisplayTime = 0;
unsigned long lastCloudTime = 0;
double peakFreqAccumulator = 0;
double peakMagAccumulator = 0;
int sampleCounter = 0;

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.begin(ssid, password);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 8000) {
    esp_task_wdt_reset(); // Keep dog happy during connection
    delay(500);
  }
}

void setup() {
  Serial.begin(115200);

  // 1. WATCHDOG (Increase timeout to 30 seconds for safety)
  esp_task_wdt_config_t wdt_config = {
    .timeout_ms = 30000, 
    .idle_core_mask = (1 << portNUM_PROCESSORS) - 1,
    .trigger_panic = true
  };
  esp_task_wdt_init(&wdt_config);
  esp_task_wdt_add(NULL);

  // 2. I2C SETUP
  Wire.begin();
  Wire.setClock(400000); 
  Wire.setTimeOut(50); 
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  mpu.begin();

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0,20);
  display.println("READY...");
  display.display();

  connectWiFi();

  // 3. MIC SETUP
  for(int i = 0; i < WINDOW_SIZE; i++) magHistory[i] = 0;
  const i2s_config_t i2s_config = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = SAMPLING_FREQ,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = (i2s_comm_format_t)(I2S_COMM_FORMAT_I2S | I2S_COMM_FORMAT_I2S_MSB),
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8, .dma_buf_len = 64, .use_apll = false
  };
  const i2s_pin_config_t pin_config = { .bck_io_num = 26, .ws_io_num = 25, .data_out_num = -1, .data_in_num = 34 };
  i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);
  i2s_set_pin(I2S_NUM_0, &pin_config);
  i2s_start(I2S_NUM_0);
}

void loop() {
  // --- AUDIO SAMPLING ---
  for (int i = 0; i < SAMPLES; i++) {
    int32_t sample = 0;
    size_t bytes_read;
    i2s_read(I2S_NUM_0, &sample, sizeof(sample), &bytes_read, 10);
    vReal[i] = (double)(sample >> 14); 
    vImag[i] = 0;
    
    // Reset watchdog frequently inside the loop
    if (i % 32 == 0) esp_task_wdt_reset(); 
  }

  // --- MATH ---
  FFT.windowing(FFT_WIN_TYP_HAMMING, FFT_FORWARD);
  FFT.compute(FFT_FORWARD);
  FFT.complexToMagnitude();

  double currentPeakFreq = FFT.majorPeak();
  double currentMaxMag = 0;
  for(int i = 2; i < (SAMPLES/2); i++) {
    if(vReal[i] > currentMaxMag) currentMaxMag = vReal[i];
  }
  
  peakFreqAccumulator += currentPeakFreq;
  peakMagAccumulator += currentMaxMag;
  sampleCounter++;

  // --- DISPLAY ---
  if (millis() - lastDisplayTime >= DISPLAY_DELAY_MS) {
    lastDisplayTime = millis();
    double avgFreq = peakFreqAccumulator / sampleCounter;
    double instantMag = peakMagAccumulator / sampleCounter;

    magHistory[bufferIndex] = instantMag;
    bufferIndex = (bufferIndex + 1) % WINDOW_SIZE;
    double fourSecAvgMag = 0;
    for(int i = 0; i < WINDOW_SIZE; i++) fourSecAvgMag += magHistory[i];
    fourSecAvgMag /= WINDOW_SIZE;
    
    sensors_event_t a, g, t;
    mpu.getEvent(&a, &g, &t);
    int posInt = 1; String posStr = "Back";
    if (a.acceleration.x > 7)      { posStr = "Right"; posInt = 2; }
    else if (a.acceleration.x < -7) { posStr = "Left";  posInt = 3; }
    else if (a.acceleration.z < -7) { posStr = "Belly"; posInt = 4; }

    bool isSnore = (avgFreq >= SNORE_LOW_HZ && avgFreq <= SNORE_HIGH_HZ && fourSecAvgMag > MIN_MAGNITUDE);

    display.clearDisplay();
    display.setCursor(0, 0);
    if (isSnore) { display.setTextSize(2); display.println("!SNORE!"); }
    else { display.setTextSize(1); display.println("Quiet..."); }
    display.setTextSize(1);
    display.setCursor(0, 22); display.printf("Pos: %s", posStr.c_str());
    display.setCursor(0, 34); display.printf("Mag: %.0f", fourSecAvgMag);
    display.setCursor(0, 46); display.printf("Freq: %.0f Hz", avgFreq);
    display.display();

    // --- CLOUD UPLOAD ---
    if (millis() - lastCloudTime >= CLOUD_UPDATE_MS) {
      lastCloudTime = millis();
      if (WiFi.status() == WL_CONNECTED) {
        HTTPClient http;
        http.begin(tsURL);
        http.setConnectTimeout(3000); 
        http.addHeader("Content-Type", "application/x-www-form-urlencoded");
        String payload = "api_key=" + apiKey + "&field1=" + String(fourSecAvgMag) + 
                         "&field2=" + String(posInt) + "&field3=" + String(isSnore ? 1 : 0) + "&field4=" + String(avgFreq);
        http.POST(payload);
        http.end();
        vTaskDelay(10); // Give the WiFi stack time to finish
      } else {
        connectWiFi();
      }
    }

    peakFreqAccumulator = 0; peakMagAccumulator = 0; sampleCounter = 0;
  }
  
  // Final yield for background tasks
  yield();
}