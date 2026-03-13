#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>

// === ESP8266 Pin Definitions ===
#define BUZZER_PIN D6
#define BUTTON_PIN D8
#define START_BUTTON_PIN D4
#define TFT_CS   D1
#define TFT_DC   D2
#define TFT_RST  D3

Adafruit_ILI9341 tft = Adafruit_ILI9341(TFT_CS, TFT_DC, TFT_RST);

// === WiFi settings ===
const char* ssid = "RBM_2.4GHz";
const char* password = "12112111";

// === Server settings (PHP script) ===
String serverName = "http://192.168.1.14/Sound_good/index.php";

// === Test settings ===
const int numFreqs = 6;
const int numLevels = 6;
int toneDuration = 3000; // ms
int frequencies[] = {250, 500, 1000, 2000, 4000, 8000}; // Hz
int levels_dB[] = {25, 40, 55, 70, 90, 100};            // dB
int levels_PWM[] = {30, 50, 80, 120, 180, 230};         // PWM "volume"

bool heard_left[6][6];
bool heard_right[6][6];

// === Offset fix สำหรับจอขอบด้านขวา ===
const int offsetX = 10;  // ปรับตามความกว้างขอบดำของจอ

// === Function Declarations ===
void drawCenteredText(const char* text, int size, int y);
void drawTestScreen(int freq, int dB, const char* earCover);
void showHeardResult(bool heard);
void showGridSummary(bool results[6][6], const char* title);
void showEarPrepScreen(const char* text, int seconds);
bool playToneWithPWMAndWait(int freq, int pwm, int duration_ms);
void connectWiFi();
void sendResultFrequency(String ear, int freq, bool heards[6]);
void fillScreenFull(uint16_t color);

// === Setup ===
void setup() {
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT);
  pinMode(START_BUTTON_PIN, INPUT_PULLUP);

  Serial.begin(115200);

  tft.begin();
  tft.setRotation(1);

  // แก้ offset สำหรับจอบางล็อต
  tft.setAddrWindow(0, 0, tft.width()-1, tft.height()-1);

  fillScreenFull(ILI9341_BLACK);

  connectWiFi();
}

  // === State Machine ===
enum AppState {
  STATE_WIFI,
  STATE_WAIT_START,
  STATE_TEST
};

AppState state = STATE_WIFI;
AppState lastState = STATE_WIFI;
unsigned long lastReconnect = 0;



void loop() {

  // วาด UI เมื่อ state เปลี่ยนเท่านั้น (ป้องกันรีเฟรชรัวๆ)
  if (state != lastState) {
    lastState = state;

    if (state == STATE_WAIT_START) {
      fillScreenFull(ILI9341_BLACK);
      drawCenteredText("Press Start to Begin", 2, 100);
    }

    if (state == STATE_WIFI) {
      fillScreenFull(ILI9341_BLACK);
      drawCenteredText("Connecting WiFi...", 2, 100);
    }
  }

  // ---------------------------
  // State machine
  // ---------------------------
  switch (state) {

    case STATE_WIFI:
      connectWiFi();
      state = STATE_WAIT_START;
      break;

    case STATE_WAIT_START:

      // เฉพาะตรงนี้! ไม่วาดจออีกแล้ว  
      // ทำแค่ logic เช็กปุ่ม และ WiFi เท่านั้น

      if (WiFi.status() != WL_CONNECTED) {
        if (millis() - lastReconnect > 8000) {
          WiFi.begin(ssid, password);
          lastReconnect = millis();
        }
      }

      if (digitalRead(START_BUTTON_PIN) == LOW) {
        delay(50);
        while (digitalRead(START_BUTTON_PIN) == LOW);
        state = STATE_TEST;
      }
      break;

    case STATE_TEST:
      runHearingTest();
      state = STATE_WAIT_START;
      break;
  }
}


// === WiFi Connect ===
void connectWiFi() {
  fillScreenFull(ILI9341_BLACK);
  drawCenteredText("Connecting WiFi...", 2, 50);

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  //WiFi.setAutoReconnect(true);
  //WiFi.persistent(true);

  unsigned long startAttemptTime = millis();
  const unsigned long wifiTimeout = 20000;

  while (WiFi.status() != WL_CONNECTED && millis() - startAttemptTime < wifiTimeout) {
    Serial.print(".");
    delay(500);
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✅ WiFi Connected!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
    fillScreenFull(ILI9341_BLACK);
    drawCenteredText("WiFi Connected!", 2, 50);
  } else {
    Serial.println("\n❌ Failed to connect WiFi");
    drawCenteredText("WiFi Failed!", 2, 50);
  }
}

// === ส่งผลการทดสอบ ===
void sendResultFrequency(String ear, int freq, bool heards[6]) {
  if (WiFi.status() == WL_CONNECTED) {
    WiFiClient client;
    HTTPClient http;
    String postData = "ear=" + ear + "&ID_User=1&frequency_hz=" + String(freq) +
                      "&db_25=" + String(heards[0]) +
                      "&db_40=" + String(heards[1]) +
                      "&db_55=" + String(heards[2]) +
                      "&db_70=" + String(heards[3]) +
                      "&db_90=" + String(heards[4]) +
                      "&db_100=" + String(heards[5]);
    http.begin(client, serverName);
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");
    int httpResponseCode = http.POST(postData);
    if (httpResponseCode > 0)
      Serial.println("✅ Data sent: " + postData);
    else
      Serial.println("❌ Error sending data");
    http.end();
    delay(300);
  } else {
    Serial.println("❌ Not connected to WiFi");
  }
}

// === Tone Function ===
bool playToneWithPWMAndWait(int freq, int pwm, int duration_ms) {
  unsigned long start = millis();
  unsigned long endTime = start + duration_ms;

  while (millis() < endTime) {
    analogWriteFreq(freq);
    analogWrite(BUZZER_PIN, pwm);
    delay(30);
    analogWrite(BUZZER_PIN, 0);
    delay(20);

    if (digitalRead(BUTTON_PIN) == HIGH) {
      analogWrite(BUZZER_PIN, 0);
      return true;
    }
  }

  analogWrite(BUZZER_PIN, 0);
  return false;
}

// === Display Functions ===
void fillScreenFull(uint16_t color) {
  // แก้ offset ขอบขวาของจอ
  tft.fillRect(0, 0, tft.width() + offsetX, tft.height(), color);
}

void drawCenteredText(const char* text, int size, int y) {
  int charWidth = 6 * size;
  int len = strlen(text);
  int screenW = tft.width() + offsetX;//tft.width() + offsetX;tft.height
  int x = (screenW - charWidth * len) / 2;
  tft.setTextSize(size);
  tft.setTextColor(ILI9341_WHITE);
  tft.setCursor(x, y);
  tft.print(text);
}

void drawTestScreen(int freq, int dB, const char* earCover) {
  fillScreenFull(ILI9341_BLACK);
  tft.setTextColor(ILI9341_WHITE);
  tft.setTextSize(2);
  tft.setCursor(10, 20);
  tft.printf("Freq: %d Hz", freq);
  tft.setCursor(10, 60);
  tft.printf("Level: %d dB", dB);
  tft.setCursor(10, 100);
  tft.println(earCover);
  tft.setCursor(10, 140);
  tft.println("Press if heard");
}

void showHeardResult(bool heard) {
  tft.setCursor(10, 200);
  tft.setTextSize(2);
  if (heard) {
    tft.setTextColor(ILI9341_GREEN);
    tft.println("Heard");
  } else {
    tft.setTextColor(ILI9341_RED);
    tft.println("Not heard");
  }
  delay(800);
}

void showGridSummary(bool results[6][6], const char* title) {
  fillScreenFull(ILI9341_BLACK);
  tft.setTextColor(ILI9341_WHITE);
  tft.setTextSize(2);
  tft.setCursor(10, 5);
  tft.print("Summary: ");
  tft.println(title);

  for (int i = 0; i < numLevels; i++) {
    int x = 40 + i * 45;
    tft.setCursor(x, 30);
    tft.print(levels_dB[i]);
  }

  for (int f = 0; f < numFreqs; f++) {
    int y = 60 + f * 28;
    tft.setTextSize(1);
    tft.setTextColor(ILI9341_WHITE);
    tft.setCursor(5, y);
    tft.print(frequencies[f]);
    tft.print("Hz");

    tft.setTextSize(2);
    for (int l = 0; l < numLevels; l++) {
      int x = 40 + l * 45;
      tft.setCursor(x, y);
      if (results[f][l]) {
        tft.setTextColor(ILI9341_GREEN);
        tft.print("1");
      } else {
        tft.setTextColor(ILI9341_RED);
        tft.print("0");
      }
    }
  }
  delay(3000);
}

void showEarPrepScreen(const char* text, int seconds) {
  fillScreenFull(ILI9341_BLACK);
  drawCenteredText(text, 2, 90);
  for (int i = seconds; i > 0; i--) {
    tft.fillRect(260, 10, 50, 30, ILI9341_BLACK);
    tft.setTextColor(ILI9341_CYAN);
    tft.setTextSize(2);
    tft.setCursor(270, 15);
    tft.printf("%ds", i);
    delay(1000);
  }
}

void runHearingTest() {

  // Reset ผลเดิม
  for (int i = 0; i < numFreqs; i++)
    for (int j = 0; j < numLevels; j++) {
      heard_left[i][j] = false;
      heard_right[i][j] = false;
    }

  // === LEFT EAR TEST ===
  showEarPrepScreen("Preparing Left Ear Test", 5);
  for (int f = 0; f < numFreqs; f++) {
    bool heardOnce = false;
    for (int l = 0; l < numLevels; l++) {
      drawTestScreen(frequencies[f], levels_dB[l], "Cover right ear");
      bool heard = playToneWithPWMAndWait(frequencies[f], levels_PWM[l], toneDuration);
      if (heard && !heardOnce) {
        heardOnce = true;
        showHeardResult(true);
        for (int m = l; m < numLevels; m++)
          heard_left[f][m] = true;
        break;
      } else if (!heardOnce) {
        heard_left[f][l] = false;
        showHeardResult(false);
      }
    }
    sendResultFrequency("left_ear", frequencies[f], heard_left[f]);
    delay(500);
  }

  // === RIGHT EAR TEST ===
  showEarPrepScreen("Preparing Right Ear Test", 5);
  for (int f = 0; f < numFreqs; f++) {
    bool heardOnce = false;
    for (int l = 0; l < numLevels; l++) {
      drawTestScreen(frequencies[f], levels_dB[l], "Cover left ear");
      bool heard = playToneWithPWMAndWait(frequencies[f], levels_PWM[l], toneDuration);
      if (heard && !heardOnce) {
        heardOnce = true;
        showHeardResult(true);
        for (int m = l; m < numLevels; m++)
          heard_right[f][m] = true;
        break;
      } else if (!heardOnce) {
        heard_right[f][l] = false;
        showHeardResult(false);
      }
    }
    sendResultFrequency("right_ear", frequencies[f], heard_right[f]);
    delay(500);
  }

  showGridSummary(heard_left, "Left Ear");
  showGridSummary(heard_right, "Right Ear");

  fillScreenFull(ILI9341_BLACK);
  drawCenteredText("Test Complete", 2, 90);
  drawCenteredText("Press Start to Restart", 1, 140);
}
