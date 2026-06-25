#include <Arduino.h>
#include <RadioLib.h>
#include <driver/i2s.h>
// Include the Codec2 library header (make sure the lib is installed)
// Depending on the specific port, it might be named codec2.h or ESP32_Codec2.h
#include "codec2.h"

// --- PIN DEFINITIONS ---

// LoRa SX1262 Pins (Ebyte E22 series SPI)
#define LORA_NSS   5
#define LORA_DIO1  2
#define LORA_NRST  15
#define LORA_BUSY  4

// I2S Microphone (INMP441)
#define I2S_MIC_PORT I2S_NUM_0
#define I2S_MIC_WS   25
#define I2S_MIC_SCK  26
#define I2S_MIC_SD   33

// I2S Speaker (MAX98357A)
#define I2S_SPK_PORT I2S_NUM_1
#define I2S_SPK_WS   27
#define I2S_SPK_BCLK 14
#define I2S_SPK_DIN  32

// Push-To-Talk Button
#define PTT_PIN      0  // BOOT button on most ESP32 boards

// --- CONFIGURATION ---
#define SAMPLE_RATE 8000
#define CODEC2_MODE CODEC2_MODE_1300  // 1300 bps (good balance of quality and bitrate for LoRa)

// LoRa Settings for Max Range (Adjust to match your local regulations)
#define FREQUENCY      433.0 // MHz 
#define BANDWIDTH      125.0 // kHz
#define SPREADING_FACTOR 10  // SF10 for long range (SF11/12 is longer but very slow)
#define CODING_RATE    5     // 4/5
#define SYNC_WORD      0x12
#define OUTPUT_POWER   22    // SX1262 can do up to 22dBm natively. Ebyte modules have external PA that uses this input to drive 30dBm.

// --- GLOBALS ---
SX1262 radio = new Module(LORA_NSS, LORA_DIO1, LORA_NRST, LORA_BUSY);
struct CODEC2 *c2;

// Codec2 Buffer Sizes
int samples_per_frame;
int bits_per_frame;
int bytes_per_frame;

bool is_transmitting = false;

// Function Prototypes
void setupI2S();
void setupLoRa();
void taskAudioTX(void *pvParameters);
void taskAudioRX(void *pvParameters);

void setup() {
  Serial.begin(115200);
  pinMode(PTT_PIN, INPUT_PULLUP);

  // 1. Initialize Codec2
  c2 = codec2_create(CODEC2_MODE);
  samples_per_frame = codec2_samples_per_frame(c2);
  bits_per_frame = codec2_bits_per_frame(c2);
  bytes_per_frame = (bits_per_frame + 7) / 8;
  
  Serial.printf("Codec2 Init: Samples/Frame: %d, Bytes/Frame: %d\n", samples_per_frame, bytes_per_frame);

  // 2. Initialize Audio Hardware
  setupI2S();

  // 3. Initialize LoRa
  setupLoRa();

  // 4. Create RTOS Tasks for handling TX and RX pipelines
  // Create TX task (Pinned to Core 1)
  xTaskCreatePinnedToCore(taskAudioTX, "AudioTX", 8192, NULL, 2, NULL, 1);
  // Create RX task (Pinned to Core 0)
  xTaskCreatePinnedToCore(taskAudioRX, "AudioRX", 8192, NULL, 2, NULL, 0);
  
  Serial.println("System Initialized. Ready to transmit/receive.");
}

void loop() {
  // Main loop can be left empty or used for low-priority status updates.
  // The FreeRTOS tasks handle the real-time audio and radio work.
  delay(100);
}

void setupLoRa() {
  Serial.print(F("[SX1262] Initializing ... "));
  int state = radio.begin(FREQUENCY, BANDWIDTH, SPREADING_FACTOR, CODING_RATE, SYNC_WORD, OUTPUT_POWER, 8, 1.6, false);
  if (state == RADIOLIB_ERR_NONE) {
    Serial.println(F("success!"));
  } else {
    Serial.print(F("failed, code "));
    Serial.println(state);
    while (true); // Halt on failure
  }
  // Start in receive mode
  radio.startReceive();
}

void setupI2S() {
  // Microphone I2S Config
  i2s_config_t mic_i2s_config = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 4,
    .dma_buf_len = 512,
    .use_apll = false,
    .tx_desc_auto_clear = false,
    .fixed_mclk = 0
  };
  
  i2s_pin_config_t mic_pin_config = {
    .bck_io_num = I2S_MIC_SCK,
    .ws_io_num = I2S_MIC_WS,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = I2S_MIC_SD
  };
  
  i2s_driver_install(I2S_MIC_PORT, &mic_i2s_config, 0, NULL);
  i2s_set_pin(I2S_MIC_PORT, &mic_pin_config);

  // Speaker I2S Config
  i2s_config_t spk_i2s_config = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 4,
    .dma_buf_len = 512,
    .use_apll = false,
    .tx_desc_auto_clear = true,
    .fixed_mclk = 0
  };

  i2s_pin_config_t spk_pin_config = {
    .bck_io_num = I2S_SPK_BCLK,
    .ws_io_num = I2S_SPK_WS,
    .data_out_num = I2S_SPK_DIN,
    .data_in_num = I2S_PIN_NO_CHANGE
  };

  i2s_driver_install(I2S_SPK_PORT, &spk_i2s_config, 0, NULL);
  i2s_set_pin(I2S_SPK_PORT, &spk_pin_config);
}

// ----------------------------------------------------------------------------
// TX TASK: Read Mic -> Codec2 Encode -> Send LoRa
// ----------------------------------------------------------------------------
void taskAudioTX(void *pvParameters) {
  short audio_buffer[samples_per_frame];
  unsigned char encoded_buffer[bytes_per_frame];
  size_t bytes_read;

  while (true) {
    if (digitalRead(PTT_PIN) == LOW) { // PTT Button Pressed
      if (!is_transmitting) {
        is_transmitting = true;
        Serial.println("--- PTT Pressed: TX Started ---");
      }
      
      // 1. Read Audio from I2S Mic
      i2s_read(I2S_MIC_PORT, &audio_buffer, sizeof(audio_buffer), &bytes_read, portMAX_DELAY);

      if (bytes_read == sizeof(audio_buffer)) {
        // 2. Encode using Codec2
        codec2_encode(c2, encoded_buffer, audio_buffer);

        // 3. Transmit over LoRa (Blocking call for simplicity, optimize for async if needed)
        int state = radio.transmit(encoded_buffer, bytes_per_frame);
        
        if (state != RADIOLIB_ERR_NONE) {
           Serial.println("TX Error!");
        }
      }
    } else {
      if (is_transmitting) {
        is_transmitting = false;
        Serial.println("--- PTT Released: RX Started ---");
        // Ensure we are back in receive mode
        radio.startReceive();
      }
      // Yield to other tasks when not transmitting
      vTaskDelay(10 / portTICK_PERIOD_MS); 
    }
  }
}

// ----------------------------------------------------------------------------
// RX TASK: Receive LoRa -> Codec2 Decode -> Write to Speaker
// ----------------------------------------------------------------------------
void taskAudioRX(void *pvParameters) {
  unsigned char encoded_buffer[bytes_per_frame];
  short decoded_audio[samples_per_frame];
  size_t bytes_written;

  while (true) {
    // Only process RX if we aren't actively transmitting
    if (!is_transmitting) {
      // Check if a LoRa packet has been received
      int state = radio.readData(encoded_buffer, bytes_per_frame);
      
      if (state == RADIOLIB_ERR_NONE) {
        // 1. Decode using Codec2
        codec2_decode(c2, decoded_audio, encoded_buffer);

        // 2. Play audio on I2S Speaker
        i2s_write(I2S_SPK_PORT, &decoded_audio, sizeof(decoded_audio), &bytes_written, portMAX_DELAY);
        
      } else if (state != RADIOLIB_ERR_RX_TIMEOUT) {
         // Ignore timeouts (normal when idle), log other errors
         vTaskDelay(5 / portTICK_PERIOD_MS); 
      }
    }
    // Yield to let the watchdog and other tasks run
    vTaskDelay(5 / portTICK_PERIOD_MS);
  }
}
