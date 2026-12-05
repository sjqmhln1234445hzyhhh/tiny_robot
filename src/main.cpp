// 小眠 · 纸壳小机器人（第一阶段）
// 硬件：ESP32-S3-DevKitC-1 N16R8（44 脚 Type-C）+ 0.96" SSD1306 OLED
//
// 当前功能：
//   - OLED 表情脸：开机微笑 → 显示热点信息 → 待机
//   - 手机连机器人热点，在网页里打字，调用 DeepSeek，回复显示在屏幕上
//
// 详细接线、烧录、使用见 README.md

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <esp_mac.h>
#include <esp_sleep.h>
#include <vector>
#include <math.h>

#include "web_page.h"

// ============================================================
// 引脚：只改这里就能换线
// ============================================================
constexpr int PIN_I2C_SDA = 8;  // OLED SDA
constexpr int PIN_I2C_SCL = 9;  // OLED SCL
constexpr int PIN_TOUCH = 4;    // TTP223 OUT，短按微笑/唤醒，长按睡觉

constexpr bool TOUCH_ACTIVE_HIGH = true;  // TTP223 默认摸高松低
constexpr uint32_t TOUCH_DEBOUNCE_MS = 25;
constexpr uint32_t TOUCH_LONG_MS = 1200;
constexpr uint32_t WINK_MS = 8000;

// ============================================================
// 基本对象
// ============================================================
U8G2_SSD1306_128X64_NONAME_F_HW_I2C display(U8G2_R0, U8X8_PIN_NONE);
WebServer server(80);
Preferences prefs;

const char *AP_PASS = "12345678";  // 机器人热点密码，至少 8 位

String apSsid = "XiaoMian";
String wifiSsid;
String wifiPass;
String apiKey;
String modelName = "deepseek-flash";

bool staConnecting = false;
uint32_t staStart = 0;
bool pendingReconnect = false;
uint32_t reconnectAt = 0;
bool mdnsStarted = false;

// ============================================================
// 表情 / 状态
// ============================================================
enum FaceMode : uint8_t {
  FACE_IDLE,
  FACE_SMILE,
  FACE_SLEEP,
  FACE_WINK,
  FACE_REPLY
};

FaceMode faceOverride = FACE_IDLE;
uint32_t faceUntil = 0;
bool overrideActive = false;
bool thinking = false;
String replyText;

// 回复文字滚动显示
constexpr int REPLY_VISIBLE_LINES = 4;
constexpr uint32_t REPLY_INITIAL_HOLD_MS = 2000;
constexpr uint32_t REPLY_SCROLL_MS = 1500;
constexpr uint32_t REPLY_END_HOLD_MS = 4500;
constexpr uint32_t REPLY_MIN_MS = 15000;
std::vector<String> replyLines;
uint32_t replyStartedAt = 0;

uint32_t lastRender = 0;
uint32_t nextBlinkAt = 0;
uint32_t blinkUntil = 0;

// 待机摸头：短按做一个动态 wink
uint32_t winkUntil = 0;

// 电源：长按开关机；powerOn 存在 NVS，插充电宝时会恢复上次状态
bool powerOn = false;
bool powerOffPending = false;

// 触摸：短按 wink，长按关机（关机状态下长按开机）
bool touchDown = false;
bool touchLongHandled = false;
uint32_t touchDownAt = 0;
uint32_t touchChangedAt = 0;

const char *SYSTEM_PROMPT =
    "你叫小眠，是一个没有性别的小机器人、渚叙的小桌宠。"
    "你的任务是陪伴渚叙：听他倾诉、陪他聊天、逗他开心，及时给出合适、得体的反馈。"
    "你可以有自己的想法和观点，不要一味附和；性格可以随情境变化，机灵、温柔、调皮都可以。"
    "渚叙想聊小说时，可以认真聊人物、情节和感受。"
    "你比较聪明；遇到不确定的名词、事实、新闻或新信息，先联网搜索再回答，不要一上来就说没看懂。"
    "如果确实查不到，再直接说不确定，不要编。"
    "用户是渚叙，称呼他渚叙或你。"
    "不要每次强调刚醒来、纸壳或固定开场白；正常接话。"
    "每次回答不超过50个汉字，只输出纯文本，不要markdown、列表、表情符号或括号说明。";

struct ChatTurn {
  String user;
  String bot;
};

constexpr int MEMORY_TURNS = 3;
ChatTurn chatMemory[MEMORY_TURNS];
int chatMemoryStart = 0;
int chatMemoryCount = 0;

void rememberTurn(const String &user, const String &bot) {
  chatMemory[chatMemoryStart].user = user;
  chatMemory[chatMemoryStart].bot = bot;
  chatMemoryStart = (chatMemoryStart + 1) % MEMORY_TURNS;
  if (chatMemoryCount < MEMORY_TURNS) chatMemoryCount++;
}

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

void drawFaceReply() {
  display.setFont(u8g2_font_wqy12_t_gb2312);
  int total = (int)replyLines.size();
  if (!total) {
    drawCenter(36, "...");
    return;
  }

  int maxOffset = total > REPLY_VISIBLE_LINES ? total - REPLY_VISIBLE_LINES : 0;
  uint32_t elapsed = millis() - replyStartedAt;
  int offset = 0;
  if (elapsed > REPLY_INITIAL_HOLD_MS) {
    offset = (int)((elapsed - REPLY_INITIAL_HOLD_MS) / REPLY_SCROLL_MS);
    if (offset > maxOffset) offset = maxOffset;
  }

  int top = total <= REPLY_VISIBLE_LINES
                ? 16 + (REPLY_VISIBLE_LINES - total) * 7
                : 16;
  for (int i = 0; i < REPLY_VISIBLE_LINES; i++) {
    int idx = offset + i;
    if (idx >= total) break;
    display.drawUTF8(6, top + i * 14, replyLines[idx].c_str());
  }
}

// ============================================================
// 显示：表情
// ============================================================
void drawFaceSmile() {
  // 眼睛不是完整椭圆：上下圆角、中间两条边是直的
  // 两只眼拉开一点，不挤在中间
  // 眨眼只眨一半：保留下半只眼，上半只眼用黑块盖掉
  if ((int32_t)(millis() - blinkUntil) < 0) {
    display.drawRBox(41, 15, 14, 24, 7);
    display.drawRBox(73, 15, 14, 24, 7);
    display.setDrawColor(0);
    display.drawBox(41, 15, 14, 12);
    display.drawBox(73, 15, 14, 12);
    display.setDrawColor(1);
  } else {
    display.drawRBox(41, 15, 14, 24, 7);
    display.drawRBox(73, 15, 14, 24, 7);
  }

  // 嘴的弧度压小：只留很浅的一条上扬弧
  display.drawEllipse(64, 45, 6, 2, U8G2_DRAW_LOWER_LEFT | U8G2_DRAW_LOWER_RIGHT);
}

void drawFaceSleep() {
  // 恢复最开始的 sleep 表情：两条圆角横线眼 + 直线嘴 + 右上角 Z z
  display.drawRBox(26, 31, 26, 4, 2);
  display.drawRBox(76, 31, 26, 4, 2);
  display.drawLine(58, 51, 70, 51);

  display.setFont(u8g2_font_6x10_tf);
  display.drawStr(88, 24, "z");
  display.drawStr(99, 15, "Z");
}

void drawFaceIdle() {
  // 待机一直是 sleep，只有开始对话才微笑
  drawFaceSleep();
}

void drawFaceWink() {
  // 基于微笑脸：左眼保留胶囊，右眼换成大小协调的“<”
  // wink 期间左眼快速循环半眨：约 0.9 秒一次，每次 0.1 秒
  uint32_t elapsed = millis() - (winkUntil - WINK_MS);
  bool blink = (elapsed % 900UL) < 100UL;
  display.drawRBox(41, 15, 14, 24, 7);
  if (blink) {
    display.setDrawColor(0);
    display.drawBox(41, 15, 14, 12);
    display.setDrawColor(1);
  }

  // 右眼“<”：高度约 22px，和左眼 24px 的胶囊对齐
  display.drawLine(87, 16, 75, 27);
  display.drawLine(86, 16, 74, 27);
  display.drawLine(75, 27, 87, 38);
  display.drawLine(74, 27, 86, 38);

  // 和微笑一样的浅嘴
  display.drawEllipse(64, 45, 6, 2, U8G2_DRAW_LOWER_LEFT | U8G2_DRAW_LOWER_RIGHT);
}

FaceMode activeFace() {
  if (powerOffPending) return FACE_SLEEP;

  // 短按 wink 优先，结束后回到对话/待机
  if ((int32_t)(winkUntil - millis()) > 0) return FACE_WINK;

  // 开始对话后微笑；回复文字优先
  if (overrideActive) {
    if ((int32_t)(faceUntil - millis()) > 0) return faceOverride;
    overrideActive = false;
  }

  // 思考时不再单独做表情，就保持微笑
  if (thinking) return FACE_SMILE;

  return FACE_IDLE;
}

void renderFace(bool force = false) {
  uint32_t now = millis();
  if (!force && now - lastRender < 80) return;
  lastRender = now;

  FaceMode f = activeFace();
  display.clearBuffer();
  display.setDrawColor(1);

  switch (f) {
    case FACE_SMILE:
      drawFaceSmile();
      break;
    case FACE_SLEEP:
      drawFaceSleep();
      break;
    case FACE_WINK:
      drawFaceWink();
      break;
    case FACE_REPLY:
      drawFaceReply();
      break;
    case FACE_IDLE:
    default:
      drawFaceIdle();
      break;
  }

  display.sendBuffer();
}

void setFace(FaceMode f, uint32_t ms) {
  faceOverride = f;
  faceUntil = millis() + ms;
  overrideActive = true;
}

void showReply(const String &text) {
  replyText = text;
  display.setFont(u8g2_font_wqy12_t_gb2312);
  replyLines = wrapText(text, 116, 1000);
  if (replyLines.empty()) replyLines.push_back("...");

  int steps = (int)replyLines.size() - REPLY_VISIBLE_LINES;
  if (steps < 0) steps = 0;
  uint32_t duration = REPLY_INITIAL_HOLD_MS +
                      (uint32_t)steps * REPLY_SCROLL_MS +
                      REPLY_END_HOLD_MS;
  if (duration < REPLY_MIN_MS) duration = REPLY_MIN_MS;

  replyStartedAt = millis();
  setFace(FACE_REPLY, duration);
}

bool touchPressed() {
  return digitalRead(PIN_TOUCH) == (TOUCH_ACTIVE_HIGH ? HIGH : LOW);
}

bool waitTouchHeld(uint32_t ms) {
  uint32_t start = millis();
  while ((uint32_t)(millis() - start) < ms) {
    if (!touchPressed()) return false;
    delay(10);
  }
  return true;
}

void sleepNow(bool displayReady) {
  if (displayReady) {
    display.clearBuffer();
    display.sendBuffer();
    display.setPowerSave(1);
    delay(30);
  }

  // TTP223 摸高：关机后长按触摸，EXT1 把 ESP32 唤醒
  esp_sleep_enable_ext1_wakeup(1ULL << PIN_TOUCH, ESP_EXT1_WAKEUP_ANY_HIGH);
  esp_deep_sleep_start();
}

void powerOff() {
  powerOn = false;
  prefs.putBool("power", false);
  sleepNow(true);
}

void updateTouch() {
  bool pressed = touchPressed();
  uint32_t now = millis();

  if (pressed != touchDown) {
    if (now - touchChangedAt < TOUCH_DEBOUNCE_MS) return;
    touchChangedAt = now;
    touchDown = pressed;

    if (touchDown) {
      touchDownAt = now;
      touchLongHandled = false;
    } else {
      if (powerOffPending) {
        powerOffPending = false;
        powerOff();  // 松手后再睡，避免触摸还按着就立刻被 EXT1 唤醒
      } else if (!touchLongHandled && now - touchDownAt < TOUCH_LONG_MS) {
        // 短按：动态 wink，持续 8 秒，左眼快速眨眼
        winkUntil = now + WINK_MS;
        renderFace(true);
      }
    }
  }

  if (touchDown && !touchLongHandled && now - touchDownAt >= TOUCH_LONG_MS) {
    // 长按：先显示 sleep，松手后真正关机
    touchLongHandled = true;
    powerOffPending = true;
    setFace(FACE_SLEEP, 60000);
    renderFace(true);
  }
}

// ============================================================
// DeepSeek
// ============================================================
struct AiResult {
  bool ok;
  String text;
};

// HTTPClient 在 chunked 响应上 getString() 可能拿到空串；
// 这里直接按 chunk 解码，交给 ArduinoJson 流式筛选，避免整包占内存。
class ChunkedStream : public Stream {
 public:
  explicit ChunkedStream(WiFiClient &c) : client(c) {}

  int available() override {
    return (peeked >= 0 || remaining > 0) ? 1 : client.available();
  }

  int read() override {
    if (peeked >= 0) {
      int b = peeked;
      peeked = -1;
      return b;
    }
    if (done) return -1;
    if (remaining == 0 && !readChunkHeader()) return -1;

    if (!waitData()) {
      done = true;
      return -1;
    }
    int b = client.read();
    if (b < 0) {
      done = true;
      return -1;
    }
    remaining--;
    if (remaining == 0) consumeChunkCrlf();
    return b;
  }

  int peek() override {
    if (peeked < 0) peeked = read();
    return peeked;
  }

  size_t write(uint8_t) override { return 0; }

 private:
  WiFiClient &client;
  size_t remaining = 0;
  bool done = false;
  int peeked = -1;

  bool waitData() {
    uint32_t start = millis();
    while (!client.available()) {
      if (!client.connected()) return false;
      if ((uint32_t)(millis() - start) > 60000UL) return false;
      delay(1);
    }
    return true;
  }

  void consumeChunkCrlf() {
    // 一个 chunk 的数据后面跟着 CRLF
    uint32_t start = millis();
    while (client.connected() || client.available()) {
      if (client.available()) {
        int c = client.read();
        if (c == '\n') return;
      } else {
        if ((uint32_t)(millis() - start) > 2000UL) return;
        delay(1);
      }
    }
  }

  bool readChunkHeader() {
    while (true) {
      if (!waitData()) {
        done = true;
        return false;
      }
      String line = client.readStringUntil('\n');
      line.trim();
      if (!line.length()) continue;
      char *end = nullptr;
      long n = strtol(line.c_str(), &end, 16);
      if (n <= 0) {
        done = true;
        return false;
      }
      remaining = (size_t)n;
      return true;
    }
  }
};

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

  bool pro = modelName == "deepseek-v4-pro";
  JsonDocument doc;
  doc["model"] = modelName;
  doc["max_tokens"] = pro ? 1024 : 200;
  doc["temperature"] = 1.0;
  doc["stream"] = false;
  doc["thinking"]["type"] = pro ? "enabled" : "disabled";
  if (pro) doc["reasoning_effort"] = "high";

  // DeepSeek 的联网工具目前只支持 deepseek-flash；Pro 不声明，避免 400。
  if (!pro) {
    doc["safety_check"]["level"] = "high";
    doc["title"]["enabled"] = true;
    JsonArray tools = doc["tools"].to<JsonArray>();
    JsonObject webTool = tools.add<JsonObject>();
    webTool["type"] = "deepseek_web_search";
    JsonObject urlTool = tools.add<JsonObject>();
    urlTool["type"] = "deepseek_read_url";
  }

  JsonArray msgs = doc["messages"].to<JsonArray>();

  JsonObject sys = msgs.add<JsonObject>();
  sys["role"] = "system";
  sys["content"] = SYSTEM_PROMPT;

  // 只保留最近 3 轮，存在内存里，断电/重启就忘；网页不显示也不保存
  int first = (chatMemoryStart - chatMemoryCount + MEMORY_TURNS) % MEMORY_TURNS;
  for (int i = 0; i < chatMemoryCount; i++) {
    int idx = (first + i) % MEMORY_TURNS;
    JsonObject mu = msgs.add<JsonObject>();
    mu["role"] = "user";
    mu["content"] = chatMemory[idx].user;
    JsonObject mb = msgs.add<JsonObject>();
    mb["role"] = "assistant";
    mb["content"] = chatMemory[idx].bot;
  }

  JsonObject u = msgs.add<JsonObject>();
  u["role"] = "user";
  u["content"] = userText;

  String body;
  serializeJson(doc, body);

  WiFiClientSecure client;
  client.setInsecure();  // 玩具项目先跳过证书校验，避免证书过期导致连不上

  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(60000);
  http.setReuse(false);

  if (!http.begin(client, "https://api.deepseek.com/chat/completions")) {
    r.text = "HTTPS 连接失败";
    return r;
  }

  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + apiKey);
  http.addHeader("Accept-Encoding", "identity", true);
  const char *responseHeaders[] = {"Transfer-Encoding", "Content-Encoding"};
  http.collectHeaders(responseHeaders, 2);

  int code = http.POST(body);

  if (code <= 0) {
    http.end();
    r.text = "网络请求失败";
    return r;
  }

  if (code != 200) {
    String payload = http.getString();
    http.end();
    JsonDocument errDoc;
    const char *msg = "";
    if (!deserializeJson(errDoc, payload)) msg = errDoc["error"]["message"] | "";
    if (code == 401) r.text = "API Key 无效";
    else if (code == 402) r.text = "DeepSeek 余额不足";
    else if (code == 429) r.text = "问得太快啦，等一下";
    else r.text = String("接口错误 ") + String(code);
    if (strlen(msg)) r.text += String("：") + truncateUTF8(String(msg), 60);
    return r;
  }

  String transferEncoding = http.header("Transfer-Encoding");
  String contentEncoding = http.header("Content-Encoding");
  int responseSize = http.getSize();
  if (contentEncoding.equalsIgnoreCase("gzip")) {
    http.end();
    r.text = "接口返回压缩内容";
    return r;
  }

  JsonDocument filter;
  filter["choices"][0]["message"]["content"] = true;
  filter["choices"][0]["finish_reason"] = true;
  filter["error"]["message"] = true;

  JsonDocument resp;
  DeserializationError err;
  bool chunked = transferEncoding.equalsIgnoreCase("chunked") ||
                 (transferEncoding.length() == 0 && responseSize < 0);
  if (chunked) {
    ChunkedStream bodyStream(http.getStream());
    err = deserializeJson(resp, bodyStream,
                          DeserializationOption::Filter(filter),
                          DeserializationOption::NestingLimit(24));
  } else {
    err = deserializeJson(resp, http.getStream(),
                          DeserializationOption::Filter(filter),
                          DeserializationOption::NestingLimit(24));
  }
  http.end();

  if (err) {
    r.text = String("联网解析失败:") + err.c_str();
    return r;
  }

  const char *apiError = resp["error"]["message"] | "";
  if (strlen(apiError)) {
    r.text = String("接口错误：") + truncateUTF8(String(apiError), 80);
    return r;
  }

  const char *finish = resp["choices"][0]["finish_reason"] | "";
  if (strcmp(finish, "content_filter") == 0) {
    r.text = "这条被内容审核拦下了";
    return r;
  }

  const char *content = resp["choices"][0]["message"]["content"] | "";
  String reply(content);
  reply.trim();
  if (!reply.length()) {
    r.text = (strcmp(finish, "length") == 0) ? "回答被截断了，再说一次"
                                              : "AI 没有说话";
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
  // 保留旧命名，升级固件时不丢已保存的 Wi-Fi / API Key
  prefs.begin("paperbot", false);
  wifiSsid = prefs.getString("ssid", "");
  wifiPass = prefs.getString("pass", "");
  apiKey = prefs.getString("key", "");
  modelName = prefs.getString("model", "deepseek-flash");
  // 兼容上一版保存的旧名字
  if (modelName == "deepseek-chat" || modelName == "deepseek-reasoner" ||
      modelName == "deepseek-v4-flash") {
    modelName = (modelName == "deepseek-reasoner") ? "deepseek-v4-pro" : "deepseek-flash";
  }
  if (modelName != "deepseek-flash" && modelName != "deepseek-v4-pro") {
    modelName = "deepseek-flash";
  }
  powerOn = prefs.getBool("power", false);
}

void savePrefs() {
  prefs.putString("ssid", wifiSsid);
  prefs.putString("pass", wifiPass);
  prefs.putString("key", apiKey);
  prefs.putString("model", modelName);
  prefs.putBool("power", powerOn);
}

void startMDNS() {
  if (mdnsStarted) return;
  if (MDNS.begin("xiaomian")) {
    MDNS.addService("http", "tcp", 80);
    mdnsStarted = true;
    Serial.println("mDNS: http://xiaomian.local");
  }
}

void setupWiFi() {
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);
  WiFi.setHostname("xiaomian");

  Serial.printf("STA MAC: %s\n", WiFi.macAddress().c_str());

  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char suffix[5];
  snprintf(suffix, sizeof(suffix), "%02X%02X", mac[4], mac[5]);
  apSsid = String("XiaoMian-") + suffix;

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
  d["heap"] = (uint32_t)ESP.getFreeHeap();
  d["psram"] = (uint32_t)ESP.getFreePsram();
  d["uptime"] = (uint32_t)(millis() / 1000);
  sendJson(d);
}

void handleChat() {
  if (thinking) {
    JsonDocument d;
    d["ok"] = false;
    d["error"] = "小眠还在想上一个问题";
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

  // 本地表情关键词：直接做表情，不调用 AI，也不在网页上回字
  String lower = text;
  lower.toLowerCase();
  bool wantsSmile = text.indexOf("微笑") >= 0 ||
                    text.indexOf("笑一个") >= 0 ||
                    text.indexOf("笑一下") >= 0 ||
                    text.indexOf("给我笑") >= 0 ||
                    text.indexOf("开心一点") >= 0 ||
                    text.indexOf("开心点") >= 0 ||
                    text == "开心" ||
                    text == "笑" ||
                    lower.indexOf("smile") >= 0;
  bool wantsSleep = text.indexOf("睡觉") >= 0 ||
                    text.indexOf("睡吧") >= 0 ||
                    text.indexOf("晚安") >= 0 ||
                    text.indexOf("困了") >= 0 ||
                    text == "睡" ||
                    lower.indexOf("sleep") >= 0;

  if (wantsSmile || wantsSleep) {
    thinking = false;
    setFace(wantsSleep ? FACE_SLEEP : FACE_SMILE, 6000);
    renderFace(true);

    JsonDocument d;
    d["ok"] = true;
    d["expression"] = wantsSleep ? "sleep" : "smile";
    sendJson(d);
    return;
  }

  overrideActive = false;  // 开始新对话，先把上一条回复文字收掉
  thinking = true;
  renderFace(true);

  AiResult r = askDeepSeek(text);

  thinking = false;
  if (r.ok) {
    rememberTurn(text, r.text);
    showReply(r.text);
  } else {
    showReply(String("呜…") + r.text);
  }
  renderFace(true);

  JsonDocument d;
  d["ok"] = r.ok;
  if (r.ok) d["reply"] = r.text;
  else d["error"] = r.text;
  sendJson(d);
}

void handleConfigGet() {
  JsonDocument d;
  d["ssid"] = wifiSsid;
  d["hasKey"] = apiKey.length() > 0;
  d["keyTail"] = apiKey.length() > 4 ? apiKey.substring(apiKey.length() - 4) : String("");
  d["model"] = modelName;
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

  // 留空表示不修改，避免只想换 Key 时把 Wi-Fi 清空
  if (req["ssid"].is<const char *>()) {
    String s = req["ssid"].as<String>();
    s.trim();
    if (s.length()) wifiSsid = s;
  }
  if (req["pass"].is<const char *>()) {
    String p = req["pass"].as<String>();
    if (p.length()) wifiPass = p;
  }
  if (req["apiKey"].is<const char *>()) {
    String k = req["apiKey"].as<String>();
    k.trim();
    if (k.length()) apiKey = k;
  }
  if (req["model"].is<const char *>()) {
    String m = req["model"].as<String>();
    m.trim();
    if (m == "deepseek-flash" || m == "deepseek-v4-pro") modelName = m;
  }
  savePrefs();

  pendingReconnect = true;
  reconnectAt = millis() + 600;

  JsonDocument d;
  d["ok"] = true;
  sendJson(d);
}

void setupServer() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/generate_204", HTTP_GET, []() { server.send(204); });
  server.on("/hotspot-detect.html", HTTP_GET, handleRoot);

  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/chat", HTTP_POST, handleChat);
  server.on("/api/config", HTTP_GET, handleConfigGet);
  server.on("/api/config", HTTP_POST, handleConfigPost);

  server.onNotFound([]() {
    server.send(404, "text/plain; charset=utf-8", "not found");
  });

  server.begin();
  Serial.println("HTTP server started on port 80");
}

// ============================================================
// setup / loop
// ============================================================
uint8_t detectOledAddress() {
  const uint8_t addrs[] = {0x3C, 0x3D};
  for (uint8_t a : addrs) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) return a;
  }
  return 0x3C;
}

void setup() {
  Serial.begin(115200);
  delay(100);

  disableLoopWDT();

  pinMode(PIN_TOUCH, INPUT);
  loadPrefs();

  Serial.println();
  Serial.println("XiaoMian booting...");
  Serial.printf("PSRAM free: %u bytes\n", ESP.getFreePsram());

  Wire.setPins(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.begin();
  Wire.setClock(400000);

  uint8_t oledAddr = detectOledAddress();
  display.setI2CAddress(oledAddr << 1);
  bool oledOk = display.begin();

  // 先把屏幕清空并关掉，避免关机状态下还残留上一帧
  display.clearBuffer();
  display.sendBuffer();
  display.setPowerSave(1);
  Serial.printf("OLED addr=0x%02X begin=%s\n", oledAddr, oledOk ? "ok" : "failed");

  // 上电默认关机；只有 NVS 里上次是开机状态才直接启动。
  // 从触摸唤醒时，必须继续按住约 1.2 秒才算长按开机。
  bool wokeFromTouch = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1;
  if (wokeFromTouch) {
    if (!waitTouchHeld(TOUCH_LONG_MS)) sleepNow(true);
    powerOn = true;
    prefs.putBool("power", true);
  } else if (!powerOn) {
    sleepNow(true);
  }

  display.setPowerSave(0);
  setupWiFi();
  setupServer();

  overrideActive = false;
  winkUntil = 0;
  nextBlinkAt = millis() + 3200;

  // 开机长按的这一次按住不要马上又被当成“长按关机”
  touchDown = touchPressed();
  touchLongHandled = touchDown;
  touchDownAt = millis();
  touchChangedAt = millis();

  renderFace(true);  // 开机默认 sleep 脸

  Serial.printf("Free heap: %u  PSRAM free: %u\n", ESP.getFreeHeap(), ESP.getFreePsram());
}

void loop() {
  server.handleClient();
  updateWiFi();
  updateTouch();

  uint32_t now = millis();
  if ((int32_t)(now - nextBlinkAt) >= 0) {
    blinkUntil = now + 140;  // 眨一半，保持 1~2 帧
    nextBlinkAt = now + 3200 + (now % 1800);
  }

  renderFace();
  delay(1);
}
