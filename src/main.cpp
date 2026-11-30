// 豆豆 · 纸壳小机器人
// ESP32-S3 + 0.96" OLED + TTP223 + MAX98357A + 2x SG90
//
// 功能：
//   - OLED 表情脸，摸头有反应（表情 + 摆手 + 啾）
//   - 手机连机器人热点，在网页里打字，调用 DeepSeek 回复
//   - 网页上传 MP3/WAV，机器人用 I2S 功放播放
//   - 不用焊接，USB 5V 供电
//
// 详细接线与使用见 README.md

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <ESP32Servo.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <Audio.h>
#include <ESPmDNS.h>
#include <esp_mac.h>
#include <vector>
#include <math.h>

#include "web_page.h"

// ============================================================
// 引脚：如果你想换线，只改这里
// ============================================================
constexpr int PIN_I2C_SDA   = 8;   // OLED SDA
constexpr int PIN_I2C_SCL   = 9;   // OLED SCL
constexpr int PIN_TOUCH     = 4;   // TTP223 I/O
constexpr int PIN_I2S_BCLK  = 5;   // MAX98357A BCLK
constexpr int PIN_I2S_LRC   = 6;   // MAX98357A LRC
constexpr int PIN_I2S_DOUT  = 7;   // MAX98357A DIN
constexpr int PIN_SERVO_L   = 10;  // 左手臂 SG90
constexpr int PIN_SERVO_R   = 11;  // 右手臂 SG90
constexpr int PIN_BUZZER    = 12;  // 无源蜂鸣器

constexpr bool TOUCH_ACTIVE_HIGH = true;  // TTP223 默认高电平有效

// ============================================================
// 基本对象
// ============================================================
U8G2_SSD1306_128X64_NONAME_F_HW_I2C display(U8G2_R0, U8X8_PIN_NONE);
WebServer server(80);
Audio audio;
Servo servoL;
Servo servoR;
Preferences prefs;

const char *AP_PASS = "12345678";

String apSsid = "PaperBot";
String wifiSsid;
String wifiPass;
String apiKey;
int volume = 60;

bool staConnecting = false;
uint32_t staStart = 0;
bool pendingReconnect = false;
uint32_t reconnectAt = 0;
bool mdnsStarted = false;

// ============================================================
// 表情 / 交互状态
// ============================================================
enum FaceMode : uint8_t {
  FACE_IDLE,
  FACE_HAPPY,
  FACE_THINK,
  FACE_REPLY,
  FACE_MUSIC,
  FACE_SLEEP,
  FACE_BOOT
};

FaceMode faceOverride = FACE_BOOT;
uint32_t faceUntil = 0;
bool overrideActive = true;
bool thinking = false;
String replyText;

uint32_t lastInteract = 0;
uint32_t touchCount = 0;
uint32_t lastTouchMs = 0;
bool touchPrev = false;

uint32_t lastRender = 0;
uint32_t nextBlink = 0;
uint32_t blinkUntil = 0;

// 舵机摆手
bool waving = false;
uint32_t waveStart = 0;
int lastWavePhase = -1;

// 蜂鸣器
bool chirping = false;
uint32_t chirpStart = 0;

// 音乐
bool musicPlaying = false;
bool musicPaused = false;
String currentSong;
uint32_t musicStart = 0;

// 文件上传
String uploadPath;
String uploadError;
File uploadFile;
bool uploading = false;

// 聊天历史（保留最近 3 轮）
struct ChatTurn {
  String role;
  String content;
};
constexpr int HISTORY_MAX = 6;
ChatTurn history[HISTORY_MAX];
int historyCount = 0;

const char *SYSTEM_PROMPT =
    "你叫豆豆，是一个住在纸壳里的小机器人，只有巴掌大。"
    "你说话短、可爱、口语化，像个小学生，有点调皮。"
    "每次回答不超过40个汉字，只输出纯文本，不要markdown、列表、表情符号或括号说明。";

// ============================================================
// 小工具
// ============================================================
bool wifiConnected() {
  return WiFi.status() == WL_CONNECTED;
}

int utf8Len(uint8_t c) {
  if ((c & 0x80) == 0) return 1;
  if ((c & 0xE0) == 0xC0) return 2;
  if ((c & 0xF0) == 0xE0) return 3;
  if ((c & 0xF8) == 0xF0) return 4;
  return 1;
}

String truncateUTF8(const String &s, size_t maxBytes) {
  if (s.length() <= maxBytes) return s;
  size_t n = maxBytes;
  while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80) n--;
  return s.substring(0, n);
}

String baseName(const String &path) {
  int i = path.lastIndexOf('/');
  return i >= 0 ? path.substring(i + 1) : path;
}

bool isAudioName(const String &name) {
  String l = name;
  l.toLowerCase();
  return l.endsWith(".mp3") || l.endsWith(".wav") || l.endsWith(".flac") ||
         l.endsWith(".m4a") || l.endsWith(".aac") || l.endsWith(".ogg");
}

String sanitizeFilename(String name) {
  int slash = name.lastIndexOf('/');
  if (slash >= 0) name = name.substring(slash + 1);
  slash = name.lastIndexOf('\\');
  if (slash >= 0) name = name.substring(slash + 1);

  String out;
  for (int i = 0; i < (int)name.length() && out.length() < 90; i++) {
    char c = name[i];
    if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
        c == '"' || c == '<' || c == '>' || c == '|' || (uint8_t)c < 0x20) {
      out += '_';
    } else {
      out += c;
    }
  }
  if (!out.length()) out = "song.mp3";
  return out;
}

String uniquePath(const String &name) {
  String path = "/music/" + name;
  if (!LittleFS.exists(path)) return path;

  int dot = name.lastIndexOf('.');
  String stem = dot > 0 ? name.substring(0, dot) : name;
  String ext = dot > 0 ? name.substring(dot) : "";
  for (int i = 1; i < 100; i++) {
    String p = "/music/" + stem + "_" + String(i) + ext;
    if (!LittleFS.exists(p)) return p;
  }
  return "/music/" + String(millis()) + ext;
}

String safeMusicName(const String &name) {
  if (!name.length()) return "";
  if (name.indexOf("..") >= 0) return "";
  if (name.indexOf('/') >= 0 || name.indexOf('\\') >= 0) return "";
  if (!isAudioName(name)) return "";
  return name;
}

// ============================================================
// 显示：文字排版
// ============================================================
int textWidth(const String &s) {
  return (int)display.getUTF8Width(s.c_str());
}

void drawCenter(int baseline, const String &s) {
  int w = textWidth(s);
  display.drawUTF8((128 - w) / 2, baseline, s.c_str());
}

String fitText(const String &s, int maxW) {
  if (textWidth(s) <= maxW) return s;
  String out;
  int i = 0;
  while (i < (int)s.length()) {
    int len = utf8Len((uint8_t)s[i]);
    if (i + len > (int)s.length()) len = 1;
    String ch = s.substring(i, i + len);
    if (textWidth(out + ch + "...") > maxW) break;
    out += ch;
    i += len;
  }
  return out + "...";
}

std::vector<String> wrapText(const String &text, int maxW, int maxLines) {
  std::vector<String> lines;
  String line;
  int i = 0;

  while (i < (int)text.length()) {
    int len = utf8Len((uint8_t)text[i]);
    if (i + len > (int)text.length()) len = 1;

    if (text[i] == '\n') {
      lines.push_back(line);
      line = "";
      i++;
      if ((int)lines.size() >= maxLines) break;
      continue;
    }
    if (text[i] == '\r') {
      i++;
      continue;
    }

    String ch = text.substring(i, i + len);
    String test = line + ch;
    if (textWidth(test) > maxW && line.length() > 0) {
      lines.push_back(line);
      line = ch;
      if ((int)lines.size() >= maxLines) {
        i += len;
        break;
      }
    } else {
      line = test;
    }
    i += len;
  }

  if ((int)lines.size() < maxLines && line.length()) lines.push_back(line);

  if (i < (int)text.length() && !lines.empty()) {
    lines.back() = fitText(lines.back() + text.substring(i), maxW);
  }
  return lines;
}

void drawWrappedText(const String &text, int maxW, int maxLines) {
  if (!text.length()) {
    display.setFont(u8g2_font_wqy12_t_gb2312);
    drawCenter(36, "...");
    return;
  }

  display.setFont(u8g2_font_wqy12_t_gb2312);
  std::vector<String> lines = wrapText(text, maxW, maxLines);
  int n = (int)lines.size();
  if (!n) return;

  int y0 = 16 + (maxLines - n) * 7;
  for (int i = 0; i < n; i++) {
    display.drawUTF8(6, y0 + i * 14, lines[i].c_str());
  }
}

// ============================================================
// 显示：表情
// ============================================================
void drawEyesIdle() {
  uint32_t now = millis();
  bool blink = now < blinkUntil;
  int sway = (int)(sin(now / 900.0) * 2.0);

  if (blink) {
    display.drawRBox(26, 31, 26, 5, 2);
    display.drawRBox(76, 31, 26, 5, 2);
  } else {
    display.drawRFrame(26, 16, 26, 32, 10);
    display.drawRFrame(76, 16, 26, 32, 10);
    display.drawBox(35 + sway, 26, 8, 12);
    display.drawBox(85 + sway, 26, 8, 12);
    display.drawBox(38 + sway, 28, 3, 3);
    display.drawBox(88 + sway, 28, 3, 3);
  }

  // 小嘴巴
  display.drawLine(57, 50, 61, 54);
  display.drawLine(61, 54, 67, 54);
  display.drawLine(67, 54, 71, 50);
}

void drawEyesHappy() {
  display.drawLine(29, 33, 38, 23);
  display.drawLine(38, 23, 47, 33);
  display.drawLine(81, 33, 90, 23);
  display.drawLine(90, 23, 99, 33);

  // 笑嘴
  display.drawCircle(64, 44, 11, U8G2_DRAW_LOWER_LEFT | U8G2_DRAW_LOWER_RIGHT);
  display.drawDisc(64, 50, 4);
  // 腮红
  display.drawDisc(21, 46, 3);
  display.drawDisc(107, 46, 3);
}

void drawFaceThink() {
  display.drawRFrame(28, 14, 24, 30, 9);
  display.drawRFrame(76, 14, 24, 30, 9);
  display.drawBox(36, 18, 7, 9);
  display.drawBox(84, 18, 7, 9);
  display.drawBox(39, 20, 3, 3);
  display.drawBox(87, 20, 3, 3);

  display.drawCircle(64, 50, 4, U8G2_DRAW_ALL);

  display.setFont(u8g2_font_6x10_tf);
  display.drawStr(82, 60, ".");
  display.drawStr(90, 60, ".");
  display.drawStr(98, 60, ".");
}

void drawFaceSleep() {
  display.drawRBox(26, 31, 26, 4, 2);
  display.drawRBox(76, 31, 26, 4, 2);
  display.drawLine(58, 51, 70, 51);

  display.setFont(u8g2_font_6x10_tf);
  display.drawStr(88, 24, "z");
  display.drawStr(99, 15, "Z");
}

void drawFaceMusic() {
  // 歌名
  display.setFont(u8g2_font_wqy12_t_gb2312);
  String title = fitText(currentSong.length() ? currentSong : "音乐", 102);
  display.drawUTF8(5, 12, title.c_str());

  // 小小的开心眼睛
  display.drawLine(20, 35, 28, 27);
  display.drawLine(28, 27, 36, 35);
  display.drawLine(44, 35, 52, 27);
  display.drawLine(52, 27, 60, 35);

  // 音符
  display.drawLine(106, 19, 106, 37);
  display.drawLine(106, 19, 115, 16);
  display.drawDisc(102, 39, 4);

  if (musicPaused) {
    display.drawBox(72, 48, 4, 9);
    display.drawBox(80, 48, 4, 9);
  } else {
    uint32_t t = millis();
    for (int i = 0; i < 6; i++) {
      int h = 5 + (int)((sin(t / 190.0 + i * 0.9) + 1.0) * 4.5);
      display.drawBox(18 + i * 8, 59 - h, 5, h);
    }
  }
}

void drawFaceBoot() {
  display.setFont(u8g2_font_6x10_tf);
  display.drawStr(4, 10, "PAPERBOT");

  display.setFont(u8g2_font_wqy12_t_gb2312);
  drawCenter(26, "手机连这个热点");

  display.setFont(u8g2_font_6x10_tf);
  String s = fitText(apSsid, 120);
  display.drawStr(4, 42, s.c_str());
  display.drawStr(4, 56, "192.168.4.1");
}

FaceMode activeFace() {
  if (thinking) return FACE_THINK;

  if (overrideActive) {
    if ((int32_t)(faceUntil - millis()) > 0) return faceOverride;
    overrideActive = false;
  }

  if (musicPlaying) return FACE_MUSIC;
  if (millis() - lastInteract > 90000UL) return FACE_SLEEP;
  return FACE_IDLE;
}

void renderFace(bool force = false) {
  uint32_t now = millis();
  if (!force && now - lastRender < 80) return;
  lastRender = now;

  FaceMode f = activeFace();
  display.clearBuffer();

  switch (f) {
    case FACE_HAPPY:
      drawEyesHappy();
      break;
    case FACE_THINK:
      drawFaceThink();
      break;
    case FACE_MUSIC:
      drawFaceMusic();
      break;
    case FACE_SLEEP:
      drawFaceSleep();
      break;
    case FACE_REPLY:
      drawWrappedText(replyText, 116, 4);
      break;
    case FACE_BOOT:
      drawFaceBoot();
      break;
    case FACE_IDLE:
    default:
      drawEyesIdle();
      if (wifiConnected()) {
        display.drawDisc(120, 8, 3);
      } else {
        display.drawCircle(120, 8, 3, U8G2_DRAW_ALL);
      }
      break;
  }

  display.sendBuffer();
}

void setFace(FaceMode f, uint32_t ms) {
  faceOverride = f;
  faceUntil = millis() + ms;
  overrideActive = true;
}

void markActive() {
  lastInteract = millis();
}

// ============================================================
// 蜂鸣器 / 舵机 / 触摸
// ============================================================
// Arduino-ESP32 2.x 用“通道”操作 LEDC，3.x 改成按引脚操作。
// 这里兼容两代核心，方便换平台。
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
constexpr int BUZZER_CHANNEL = -1;
void buzzerSetup() { ledcAttach(PIN_BUZZER, 2000, 10); }
void buzzerTone(uint32_t f) { ledcWriteTone(PIN_BUZZER, f); }
void buzzerOff() { ledcWrite(PIN_BUZZER, 0); }
#else
constexpr int BUZZER_CHANNEL = 15;  // 避开舵机库用的低通道
void buzzerSetup() {
  ledcSetup(BUZZER_CHANNEL, 2000, 10);
  ledcAttachPin(PIN_BUZZER, BUZZER_CHANNEL);
}
void buzzerTone(uint32_t f) { ledcWriteTone(BUZZER_CHANNEL, f); }
void buzzerOff() { ledcWrite(BUZZER_CHANNEL, 0); }
#endif

void chirp() {
  if (musicPlaying) return;  // 放歌时不要混音
  chirping = true;
  chirpStart = millis();
}

void updateBuzzer() {
  if (!chirping) return;
  uint32_t t = millis() - chirpStart;
  if (t < 70) {
    buzzerTone(1750);
  } else if (t < 140) {
    buzzerTone(2350);
  } else {
    buzzerOff();
    chirping = false;
  }
}

void setupServos() {
  servoL.setPeriodHertz(50);
  servoR.setPeriodHertz(50);
  servoL.attach(PIN_SERVO_L, 500, 2400);
  servoR.attach(PIN_SERVO_R, 500, 2400);
  servoL.write(90);
  servoR.write(90);
}

void updateServos() {
  if (!waving) return;
  uint32_t t = millis() - waveStart;
  if (t > 1500) {
    waving = false;
    servoL.write(90);
    servoR.write(90);
    return;
  }

  int phase = (t / 170) % 4;
  if (phase == lastWavePhase) return;
  lastWavePhase = phase;

  int a = 90, b = 90;
  switch (phase) {
    case 0: a = 120; b = 60; break;
    case 1: a = 90;  b = 90; break;
    case 2: a = 60;  b = 120; break;
    default: a = 90; b = 90; break;
  }
  servoL.write(a);
  servoR.write(b);
}

void pat() {
  markActive();
  touchCount++;
  setFace(FACE_HAPPY, 2600);
  waving = true;
  waveStart = millis();
  lastWavePhase = -1;
  chirp();
}

void pollTouch() {
  bool t = digitalRead(PIN_TOUCH);
  if (!TOUCH_ACTIVE_HIGH) t = !t;

  uint32_t now = millis();
  if (t && !touchPrev && now - lastTouchMs > 450) {
    lastTouchMs = now;
    pat();
  }
  touchPrev = t;
}

// ============================================================
// 音频 / 歌曲
// ============================================================
int volumeToAudio(int v) {
  if (v < 0) v = 0;
  if (v > 100) v = 100;
  return (v * 21 + 50) / 100;
}

void applyVolume() {
  audio.setVolume((uint8_t)volumeToAudio(volume));
}

void setupAudio() {
  audio.setPinout(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DOUT);
  applyVolume();
}

bool playSong(const String &name) {
  String safe = safeMusicName(name);
  if (!safe.length()) return false;

  String path = "/music/" + safe;
  if (!LittleFS.exists(path)) return false;

  audio.stopSong();
  musicPaused = false;

  if (!audio.connecttoFS(LittleFS, path.c_str())) return false;

  musicPlaying = true;
  currentSong = safe;
  musicStart = millis();
  markActive();
  return true;
}

void stopMusic() {
  audio.stopSong();
  musicPlaying = false;
  musicPaused = false;
  currentSong = "";
  markActive();
}

void updateMusicState() {
  if (musicPlaying && !musicPaused && millis() - musicStart > 1500 && !audio.isRunning()) {
    musicPlaying = false;
    currentSong = "";
  }
}

// ============================================================
// DeepSeek
// ============================================================
struct AiResult {
  bool ok;
  String text;
};

void pushHistory(const String &role, const String &content) {
  if (historyCount >= HISTORY_MAX) {
    for (int i = 2; i < HISTORY_MAX; i++) history[i - 2] = history[i];
    historyCount = HISTORY_MAX - 2;
  }
  history[historyCount].role = role;
  history[historyCount].content = truncateUTF8(content, 400);
  historyCount++;
}

AiResult askDeepSeek(const String &userText) {
  AiResult r;
  r.ok = false;

  if (!apiKey.length()) {
    r.text = "还没有填 API Key";
    return r;
  }
  if (!wifiConnected()) {
    r.text = "机器人还没连上网";
    return r;
  }

  JsonDocument doc;
  doc["model"] = "deepseek-chat";
  doc["max_tokens"] = 90;
  doc["temperature"] = 1.1;

  JsonArray msgs = doc["messages"].to<JsonArray>();

  JsonObject sys = msgs.add<JsonObject>();
  sys["role"] = "system";
  sys["content"] = SYSTEM_PROMPT;

  for (int i = 0; i < historyCount; i++) {
    JsonObject m = msgs.add<JsonObject>();
    m["role"] = history[i].role;
    m["content"] = history[i].content;
  }

  JsonObject u = msgs.add<JsonObject>();
  u["role"] = "user";
  u["content"] = userText;

  String body;
  serializeJson(doc, body);

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(25000);
  http.setReuse(false);

  if (!http.begin(client, "https://api.deepseek.com/chat/completions")) {
    r.text = "HTTPS 连接失败";
    return r;
  }

  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", "Bearer " + apiKey);

  int code = http.POST(body);
  String payload = http.getString();
  http.end();

  if (code <= 0) {
    r.text = "网络请求失败";
    return r;
  }

  if (code != 200) {
    JsonDocument errDoc;
    const char *msg = "";
    if (!deserializeJson(errDoc, payload)) msg = errDoc["error"]["message"] | "";
    if (code == 401) r.text = "API Key 无效";
    else if (code == 402) r.text = "DeepSeek 余额不足";
    else if (code == 429) r.text = "问得太快啦，等一下";
    else r.text = String("接口错误 ") + code;
    if (strlen(msg)) r.text += String("：") + truncateUTF8(String(msg), 60);
    return r;
  }

  JsonDocument resp;
  DeserializationError err = deserializeJson(resp, payload);
  if (err) {
    r.text = "返回内容看不懂";
    return r;
  }

  const char *content = resp["choices"][0]["message"]["content"] | "";
  String reply(content);
  reply.trim();
  if (!reply.length()) {
    r.text = "AI 没有说话";
    return r;
  }

  r.ok = true;
  r.text = truncateUTF8(reply, 600);
  return r;
}

// ============================================================
// Wi-Fi / 配置
// ============================================================
void loadPrefs() {
  prefs.begin("paperbot", false);
  wifiSsid = prefs.getString("ssid", "");
  wifiPass = prefs.getString("pass", "");
  apiKey = prefs.getString("key", "");
  volume = prefs.getInt("vol", 60);
  if (volume < 0 || volume > 100) volume = 60;
}

void savePrefs() {
  prefs.putString("ssid", wifiSsid);
  prefs.putString("pass", wifiPass);
  prefs.putString("key", apiKey);
  prefs.putInt("vol", volume);
}

void startMDNS() {
  if (mdnsStarted) return;
  if (MDNS.begin("paperbot")) {
    MDNS.addService("http", "tcp", 80);
    mdnsStarted = true;
    Serial.println("mDNS: http://paperbot.local");
  }
}

void setupWiFi() {
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);
  WiFi.setHostname("paperbot");

  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char suffix[5];
  snprintf(suffix, sizeof(suffix), "%02X%02X", mac[4], mac[5]);
  apSsid = String("PaperBot-") + suffix;

  if (!WiFi.softAP(apSsid.c_str(), AP_PASS)) {
    Serial.println("AP 启动失败");
  }

  Serial.printf("AP: %s  password: %s\n", apSsid.c_str(), AP_PASS);
  Serial.printf("AP IP: %s\n", WiFi.softAPIP().toString().c_str());

  if (wifiSsid.length()) {
    WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
    staConnecting = true;
    staStart = millis();
  }
}

void applyReconnect() {
  pendingReconnect = false;
  WiFi.disconnect(false, false);
  delay(100);

  if (wifiSsid.length()) {
    WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
    staConnecting = true;
    staStart = millis();
    Serial.printf("Connecting to %s ...\n", wifiSsid.c_str());
  } else {
    staConnecting = false;
  }
}

void updateWiFi() {
  if (pendingReconnect && (int32_t)(millis() - reconnectAt) >= 0) {
    applyReconnect();
  }

  if (staConnecting) {
    if (wifiConnected()) {
      staConnecting = false;
      Serial.printf("Wi-Fi connected: %s\n", WiFi.localIP().toString().c_str());
      startMDNS();
    } else if (millis() - staStart > 20000UL) {
      staConnecting = false;
      Serial.println("Wi-Fi connect timeout");
    }
  }

  if (wifiConnected()) startMDNS();
}

// ============================================================
// 网页 API
// ============================================================
void sendJson(JsonDocument &doc, int code = 200) {
  String out;
  serializeJson(doc, out);
  server.send(code, "application/json; charset=utf-8", out);
}

void listFiles(JsonDocument &doc) {
  JsonArray arr = doc["files"].to<JsonArray>();
  File dir = LittleFS.open("/music");
  if (dir && dir.isDirectory()) {
    File f = dir.openNextFile();
    while (f) {
      if (!f.isDirectory()) {
        JsonObject o = arr.add<JsonObject>();
        o["name"] = baseName(String(f.name()));
        o["size"] = (uint32_t)f.size();
      }
      f = dir.openNextFile();
    }
  }
  doc["free"] = (uint32_t)(LittleFS.totalBytes() - LittleFS.usedBytes());
  doc["total"] = (uint32_t)LittleFS.totalBytes();
}

void handleRoot() {
  server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

void handleStatus() {
  JsonDocument d;
  d["wifi"] = wifiConnected();
  d["staIp"] = WiFi.localIP().toString();
  d["apIp"] = WiFi.softAPIP().toString();
  d["apSsid"] = apSsid;
  d["rssi"] = WiFi.RSSI();
  d["playing"] = musicPlaying;
  d["paused"] = musicPaused;
  d["song"] = currentSong;
  d["volume"] = volume;
  d["touch"] = (uint32_t)touchCount;
  d["heap"] = (uint32_t)ESP.getFreeHeap();
  d["psram"] = (uint32_t)ESP.getFreePsram();
  d["uptime"] = (uint32_t)(millis() / 1000);
  sendJson(d);
}

void handleChat() {
  if (thinking) {
    JsonDocument d;
    d["ok"] = false;
    d["error"] = "豆豆还在想上一个问题";
    sendJson(d, 429);
    return;
  }

  String body = server.arg("plain");
  JsonDocument req;
  if (!body.length() || deserializeJson(req, body)) {
    JsonDocument d;
    d["ok"] = false;
    d["error"] = "请求格式不对";
    sendJson(d, 400);
    return;
  }

  String text = req["text"] | "";
  text.trim();
  if (!text.length()) {
    JsonDocument d;
    d["ok"] = false;
    d["error"] = "说点什么吧";
    sendJson(d, 400);
    return;
  }
  text = truncateUTF8(text, 210);

  markActive();
  thinking = true;
  setFace(FACE_THINK, 0);
  renderFace(true);

  AiResult r = askDeepSeek(text);

  thinking = false;
  if (r.ok) {
    replyText = r.text;
    setFace(FACE_REPLY, 15000);
    pushHistory("user", text);
    pushHistory("assistant", r.text);
  } else {
    replyText = "呜…" + r.text;
    setFace(FACE_REPLY, 9000);
  }
  renderFace(true);

  JsonDocument d;
  d["ok"] = r.ok;
  if (r.ok) d["reply"] = r.text;
  else d["error"] = r.text;
  sendJson(d);
}

void handleFiles() {
  JsonDocument d;
  listFiles(d);
  sendJson(d);
}

void handlePlay() {
  JsonDocument req;
  if (deserializeJson(req, server.arg("plain"))) {
    JsonDocument d;
    d["ok"] = false;
    d["error"] = "请求格式不对";
    sendJson(d, 400);
    return;
  }

  String name = req["name"] | "";
  JsonDocument d;
  if (!safeMusicName(name).length()) {
    d["ok"] = false;
    d["error"] = "文件名不对";
    sendJson(d, 400);
    return;
  }

  bool ok = playSong(name);
  d["ok"] = ok;
  if (!ok) d["error"] = "播放失败，文件可能损坏";
  sendJson(d);
}

void handlePause() {
  JsonDocument d;
  if (!musicPlaying) {
    d["ok"] = false;
    d["error"] = "没有在放歌";
    sendJson(d);
    return;
  }
  audio.pauseResume();
  musicPaused = !musicPaused;
  markActive();
  d["ok"] = true;
  d["paused"] = musicPaused;
  sendJson(d);
}

void handleStop() {
  stopMusic();
  JsonDocument d;
  d["ok"] = true;
  sendJson(d);
}

void handleVolume() {
  JsonDocument req;
  if (deserializeJson(req, server.arg("plain"))) {
    JsonDocument d;
    d["ok"] = false;
    sendJson(d, 400);
    return;
  }
  int v = req["v"] | volume;
  if (v < 0) v = 0;
  if (v > 100) v = 100;
  volume = v;
  applyVolume();
  prefs.putInt("vol", volume);

  JsonDocument d;
  d["ok"] = true;
  d["volume"] = volume;
  sendJson(d);
}

void handleDelete() {
  JsonDocument req;
  if (deserializeJson(req, server.arg("plain"))) {
    JsonDocument d;
    d["ok"] = false;
    sendJson(d, 400);
    return;
  }

  String name = req["name"] | "";
  String safe = safeMusicName(name);
  JsonDocument d;
  if (!safe.length()) {
    d["ok"] = false;
    d["error"] = "文件名不对";
    sendJson(d, 400);
    return;
  }

  if (musicPlaying && currentSong == safe) stopMusic();
  bool ok = LittleFS.remove("/music/" + safe);
  d["ok"] = ok;
  if (!ok) d["error"] = "删除失败";
  sendJson(d);
}

void handlePat() {
  pat();
  JsonDocument d;
  d["ok"] = true;
  d["touch"] = (uint32_t)touchCount;
  sendJson(d);
}

void handleConfigGet() {
  JsonDocument d;
  d["ssid"] = wifiSsid;
  d["hasKey"] = apiKey.length() > 0;
  d["keyTail"] = apiKey.length() > 4 ? apiKey.substring(apiKey.length() - 4) : "";
  d["apSsid"] = apSsid;
  sendJson(d);
}

void handleConfigPost() {
  JsonDocument req;
  if (deserializeJson(req, server.arg("plain"))) {
    JsonDocument d;
    d["ok"] = false;
    d["error"] = "请求格式不对";
    sendJson(d, 400);
    return;
  }

  if (req["ssid"].is<const char *>()) wifiSsid = req["ssid"].as<String>();
  if (req["pass"].is<const char *>()) wifiPass = req["pass"].as<String>();
  if (req["apiKey"].is<const char *>()) apiKey = req["apiKey"].as<String>();

  wifiSsid.trim();
  apiKey.trim();
  savePrefs();

  pendingReconnect = true;
  reconnectAt = millis() + 600;

  JsonDocument d;
  d["ok"] = true;
  sendJson(d);

  markActive();
  setFace(FACE_BOOT, 9000);
}

void handleUpload() {
  HTTPUpload &up = server.upload();

  if (up.status == UPLOAD_FILE_START) {
    uploadError = "";
    uploading = true;
    uploadPath = "";

    String name = sanitizeFilename(up.filename);
    if (!isAudioName(name)) {
      uploadError = "只支持 MP3/WAV/FLAC/M4A/OGG";
      return;
    }
    if (LittleFS.totalBytes() - LittleFS.usedBytes() < 1024 * 1024) {
      uploadError = "存储空间不够";
      return;
    }

    if (musicPlaying) stopMusic();
    LittleFS.mkdir("/music");
    uploadPath = uniquePath(name);
    uploadFile = LittleFS.open(uploadPath, "w");
    if (!uploadFile) uploadError = "打不开存储";

  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (uploadFile && !uploadError.length()) {
      size_t w = uploadFile.write(up.buf, up.currentSize);
      if (w != up.currentSize) uploadError = "写入失败，空间可能不够";
    }

  } else if (up.status == UPLOAD_FILE_END) {
    if (uploadFile) uploadFile.close();
    if (uploadError.length() && uploadPath.length()) LittleFS.remove(uploadPath);
    uploading = false;

  } else if (up.status == UPLOAD_FILE_ABORTED) {
    if (uploadFile) uploadFile.close();
    if (uploadPath.length()) LittleFS.remove(uploadPath);
    uploadError = "上传中断";
    uploading = false;
  }
}

void handleUploadDone() {
  JsonDocument d;
  if (uploadError.length() || !uploadPath.length()) {
    d["ok"] = false;
    d["error"] = uploadError.length() ? uploadError : "上传失败";
  } else {
    d["ok"] = true;
    d["name"] = baseName(uploadPath);
  }
  sendJson(d);
}

void setupServer() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/generate_204", HTTP_GET, []() { server.send(204); });
  server.on("/hotspot-detect.html", HTTP_GET, handleRoot);

  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/chat", HTTP_POST, handleChat);
  server.on("/api/files", HTTP_GET, handleFiles);
  server.on("/api/play", HTTP_POST, handlePlay);
  server.on("/api/pause", HTTP_POST, handlePause);
  server.on("/api/stop", HTTP_POST, handleStop);
  server.on("/api/volume", HTTP_POST, handleVolume);
  server.on("/api/delete", HTTP_POST, handleDelete);
  server.on("/api/pat", HTTP_POST, handlePat);
  server.on("/api/config", HTTP_GET, handleConfigGet);
  server.on("/api/config", HTTP_POST, handleConfigPost);
  server.on("/api/upload", HTTP_POST, handleUploadDone, handleUpload);

  server.onNotFound([]() {
    server.send(404, "text/plain; charset=utf-8", "not found");
  });

  server.begin();
  Serial.println("HTTP server started on port 80");
}

// ============================================================
// setup / loop
// ============================================================
void setup() {
  Serial.begin(115200);
  delay(300);

  disableLoopWDT();

  Serial.println();
  Serial.println("PaperBot booting...");
  Serial.printf("PSRAM free: %u bytes\n", ESP.getFreePsram());

  loadPrefs();

  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS mount failed");
  }
  LittleFS.mkdir("/music");

  Wire.setPins(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.begin();
  Wire.setClock(400000);
  display.begin();

  pinMode(PIN_TOUCH, INPUT);
  buzzerSetup();
  buzzerOff();

  setupServos();
  setupAudio();
  setupWiFi();
  setupServer();

  randomSeed((uint32_t)ESP.getEfuseMac());
  nextBlink = millis() + random(2500, 6000);
  lastInteract = millis();
  setFace(FACE_BOOT, 12000);
  renderFace(true);

  Serial.printf("Free heap: %u  PSRAM free: %u\n", ESP.getFreeHeap(), ESP.getFreePsram());
}

void loop() {
  server.handleClient();
  updateWiFi();
  pollTouch();
  updateServos();
  updateBuzzer();
  audio.loop();
  updateMusicState();
  renderFace();

  uint32_t now = millis();
  if (now > nextBlink) {
    blinkUntil = now + 120;
    nextBlink = now + random(2800, 6500);
  }

  delay(1);
}
