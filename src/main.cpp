// 小眠 · 纸壳小机器人（当前阶段）
// 硬件：ESP32-S3-DevKitC-1 N16R8（44 脚 Type-C）+ 0.96" SSD1306 OLED
//
// 当前功能：
//   - 插电常开，无开关机、无深度睡眠
//   - 长按触摸约 1.2 秒切换「背单词模式」；学习时短按在英文单词页与中文释义页间切换，双击下一个词
//   - AI 模式：待机显示「我是小眠，很高兴为你服务~」；回复文字自动滚动后回待机
//   - 手机网页：聊天 / 学习 / 设置；学习页可选词书、起始词序号、按单词查找/跳转、发音，例句常显
//   - 离线词库：真题核心乱序 3051 词 / 大纲完整乱序 5532 词，丰富中文释义与真题例句
//   - 联网后 NTP 自动对时；当前不依赖时间显示内容
//
// 详细接线、烧录、使用见 README.md

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <esp_mac.h>
#include <esp_system.h>
#include <time.h>
#include <vector>

#include "web_page.h"
#include "vocab_fonts.h"

// ============================================================
// 引脚：只改这里就能换线
// ============================================================
constexpr int PIN_I2C_SDA = 8;  // OLED SDA
constexpr int PIN_I2C_SCL = 9;  // OLED SCL
constexpr int PIN_TOUCH = 4;    // TTP223 OUT：长按切换学习模式，短按/双击背单词操作

constexpr bool TOUCH_ACTIVE_HIGH = true;  // TTP223 默认摸高松低
constexpr uint32_t TOUCH_DEBOUNCE_MS = 25;
constexpr uint32_t TOUCH_LONG_MS = 1200;
constexpr uint32_t TOUCH_DOUBLE_MS = 340;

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
// 显示 / 状态
// ============================================================
bool thinking = false;

// 回复文字滚动显示：offset 是当前顶行
constexpr int REPLY_VISIBLE_LINES = 4;
constexpr uint32_t REPLY_INITIAL_HOLD_MS = 2000;
constexpr uint32_t REPLY_SCROLL_MS = 1500;
constexpr uint32_t REPLY_END_HOLD_MS = 4500;
constexpr uint32_t REPLY_MIN_MS = 15000;
std::vector<String> replyLines;
int replyOffset = 0;
bool replyActive = false;
uint32_t replyShowAt = 0;
uint32_t replyNextStepAt = 0;
uint32_t replyEndAt = 0;

uint32_t lastRender = 0;

// 背单词 / 学习模式（与 AI 聊天模式互斥）
struct VocabEntry {
  String word;
  String ipa;
  String meaning;
  String example;
  String exampleZh;
};

constexpr int STUDY_VISIBLE_LINES = 4;
constexpr uint32_t STUDY_SCROLL_FIRST_MS = 1800;
constexpr uint32_t STUDY_SCROLL_MS = 1300;

struct VocabList {
  String id;
  String name;
  int count = 0;
  String dataPath;
  String indexPath;
  String wordsPath;
};

std::vector<VocabList> vocabLists;
int defaultListIndex = 0;
int studyListIndex = 0;
bool vocabReady = false;

bool studyMode = false;
bool studyActive = false;
bool studyCompleted = false;
bool studyRevealed = false;
int studyIndex = 0;
VocabEntry studyEntry;
std::vector<String> studyMeaningLines;
int studyMeaningOffset = 0;
uint32_t studyNextScrollAt = 0;

// 触摸：只负责学习模式长按切换、短按显示释义、双击下一词；电源常开
bool touchDown = false;
bool touchLongHandled = false;
bool touchSecondTap = false;
bool tapPending = false;
uint32_t touchDownAt = 0;
uint32_t touchChangedAt = 0;
uint32_t tapPendingAt = 0;

// 时间：联网后 NTP 对时；没有 RTC，断电后要重新同步
bool timeConfigured = false;
bool timeReady = false;
uint32_t lastTimeConfigAt = 0;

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

void updateTime() {
  if (!wifiConnected()) return;

  uint32_t now = millis();
  // 首次启动或对时失败时，每 30 秒再试一次。NTP 是异步的，不阻塞。
  if (!timeReady &&
      (!timeConfigured ||
       (uint32_t)(now - lastTimeConfigAt) >= 30000UL)) {
    configTzTime("CST-8", "ntp.aliyun.com", "pool.ntp.org", "time.google.com");
    timeConfigured = true;
    lastTimeConfigAt = now;
  }

  struct tm tm;
  if (getLocalTime(&tm, 0) && tm.tm_year + 1900 >= 2024) {
    if (!timeReady) Serial0.println("NTP time synced");
    timeReady = true;
  }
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

// ============================================================
// 词库（LittleFS /vocab）
// ============================================================
void clearStudyEntry() {
  studyEntry = VocabEntry();
  studyMeaningLines.clear();
  studyMeaningOffset = 0;
}

void loadVocabMeta() {
  vocabReady = false;
  vocabLists.clear();
  defaultListIndex = 0;
  studyListIndex = 0;

  if (!LittleFS.begin(true)) {
    Serial0.println("LittleFS mount failed");
    return;
  }
  Serial0.printf("LittleFS total=%u used=%u bytes\n",
                 (unsigned)LittleFS.totalBytes(), (unsigned)LittleFS.usedBytes());

  File metaFile = LittleFS.open("/vocab/meta.json", "r");
  if (!metaFile) {
    Serial0.println("Vocab meta missing (uploadfs needed)");
    return;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, metaFile);
  metaFile.close();
  if (err) {
    Serial0.printf("Vocab meta parse failed: %s\n", err.c_str());
    return;
  }

  auto addList = [&](const String &id, const String &name, int count,
                     const String &dataName, const String &indexName,
                     const String &wordsName) {
    VocabList list;
    list.id = id;
    list.name = name;
    list.count = count;
    list.dataPath = String("/vocab/") + dataName;
    list.indexPath = String("/vocab/") + indexName;
    list.wordsPath = wordsName.length() ? String("/vocab/") + wordsName : String();
    if (list.id.length() == 0 || list.count <= 0 ||
        !LittleFS.exists(list.dataPath) || !LittleFS.exists(list.indexPath)) {
      Serial0.printf("Vocab list invalid: %s\n", list.id.c_str());
      return;
    }
    File idxFile = LittleFS.open(list.indexPath, "r");
    size_t needBytes = (size_t)(list.count + 1) * 4;
    if (!idxFile || idxFile.size() < needBytes) {
      Serial0.printf("Vocab index invalid: %s\n", list.id.c_str());
      if (idxFile) idxFile.close();
      return;
    }
    idxFile.close();
    if (list.wordsPath.length() && !LittleFS.exists(list.wordsPath)) {
      Serial0.printf("Vocab words file missing: %s\n", list.id.c_str());
      list.wordsPath = "";
    }
    vocabLists.push_back(list);
  };

  if (doc["lists"].is<JsonArray>()) {
    for (JsonObject item : doc["lists"].as<JsonArray>()) {
      addList(String(item["id"] | ""), String(item["name"] | ""),
              item["count"] | 0, String(item["data"] | "kaoyan.tsv"),
              String(item["index"] | ""), String(item["words"] | ""));
    }
  } else if (doc["count"].is<int>()) {
    // Backward compatible with a single-list meta.json.
    addList(String("core"), String(doc["name"] | "考研词汇"),
            doc["count"] | 0, String(doc["data"] | "core.tsv"),
            String(doc["index"] | "core.idx"), String(""));
  }

  if (vocabLists.empty()) {
    Serial0.println("Vocab data unavailable");
    return;
  }

  const char *defId = doc["default"] | "";
  for (int i = 0; i < (int)vocabLists.size(); i++) {
    if (vocabLists[i].id == defId) {
      defaultListIndex = i;
      break;
    }
  }
  studyListIndex = defaultListIndex;
  vocabReady = true;
  Serial0.printf("Vocab ready: %u lists\n", (unsigned)vocabLists.size());
  for (const VocabList &list : vocabLists) {
    Serial0.printf("  %s: %d words\n", list.id.c_str(), list.count);
  }
}

int findVocabListIndex(const String &id) {
  for (int i = 0; i < (int)vocabLists.size(); i++) {
    if (vocabLists[i].id == id) return i;
  }
  return -1;
}

bool loadVocabEntry(int listIndex, int index, VocabEntry &entry) {
  if (!vocabReady || listIndex < 0 || listIndex >= (int)vocabLists.size()) return false;
  const VocabList &list = vocabLists[listIndex];
  if (index < 0 || index >= list.count) return false;

  File idxFile = LittleFS.open(list.indexPath, "r");
  if (!idxFile) return false;
  if (!idxFile.seek((uint32_t)index * 4)) {
    idxFile.close();
    return false;
  }
  uint8_t b[4];
  if (idxFile.read(b, 4) != 4) {
    idxFile.close();
    return false;
  }
  idxFile.close();
  uint32_t offset = (uint32_t)b[0] | ((uint32_t)b[1] << 8) |
                    ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);

  File dataFile = LittleFS.open(list.dataPath, "r");
  if (!dataFile) return false;
  if (!dataFile.seek(offset)) {
    dataFile.close();
    return false;
  }
  String line = dataFile.readStringUntil('\n');
  dataFile.close();

  int t1 = line.indexOf('\t');
  int t2 = (t1 >= 0) ? line.indexOf('\t', t1 + 1) : -1;
  int t3 = (t2 >= 0) ? line.indexOf('\t', t2 + 1) : -1;
  int t4 = (t3 >= 0) ? line.indexOf('\t', t3 + 1) : -1;
  if (t1 < 0 || t2 < 0 || t3 < 0 || t4 < 0) return false;

  entry.word = line.substring(0, t1);
  entry.ipa = line.substring(t1 + 1, t2);
  entry.meaning = line.substring(t2 + 1, t3);
  entry.example = line.substring(t3 + 1, t4);
  entry.exampleZh = line.substring(t4 + 1);
  entry.exampleZh.trim();
  return entry.word.length() && entry.ipa.length() && entry.meaning.length();
}

int findWordIndexByExact(int listIndex, const String &word) {
  if (!vocabReady || listIndex < 0 || listIndex >= (int)vocabLists.size()) return -1;
  const VocabList &list = vocabLists[listIndex];
  if (!list.wordsPath.length()) return -1;
  String q = word;
  q.trim();
  q.toLowerCase();
  if (!q.length()) return -1;
  File f = LittleFS.open(list.wordsPath, "r");
  if (!f) return -1;
  int idx = 0;
  int exactCase = -1;
  int exactLower = -1;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (!line.length()) continue;
    if (line == word && exactCase < 0) exactCase = idx;
    String low = line;
    low.toLowerCase();
    if (low == q && exactLower < 0) exactLower = idx;
    idx++;
  }
  f.close();
  return exactCase >= 0 ? exactCase : exactLower;
}

// ============================================================
// 学习模式显示
// ============================================================
void drawStudyWord() {
  display.setFont(vocab_font_word14);
  int ww = (int)display.getUTF8Width(studyEntry.word.c_str());
  if (ww > 124) {
    display.setFont(vocab_font_word13);
    ww = (int)display.getUTF8Width(studyEntry.word.c_str());
  }
  int x = (128 - ww) / 2;
  if (x < 0) x = 0;
  display.drawUTF8(x, 28, studyEntry.word.c_str());

  display.setFont(vocab_font_ipa11);
  int wi = (int)display.getUTF8Width(studyEntry.ipa.c_str());
  int xi = (128 - wi) / 2;
  if (xi < 0) xi = 0;
  display.drawUTF8(xi, 49, studyEntry.ipa.c_str());
}

void drawStudyMeaning() {
  display.setFont(u8g2_font_wqy12_t_gb2312);
  int total = (int)studyMeaningLines.size();
  if (total == 0) {
    drawCenter(37, studyEntry.meaning);
    return;
  }
  int maxOffset = total > STUDY_VISIBLE_LINES ? total - STUDY_VISIBLE_LINES : 0;
  int offset = studyMeaningOffset;
  if (offset < 0) offset = 0;
  if (offset > maxOffset) offset = maxOffset;

  int top = total <= STUDY_VISIBLE_LINES
                ? 16 + (STUDY_VISIBLE_LINES - total) * 7
                : 16;
  for (int i = 0; i < STUDY_VISIBLE_LINES; i++) {
    int idx = offset + i;
    if (idx >= total) break;
    display.drawUTF8(6, top + i * 14, studyMeaningLines[idx].c_str());
  }
}

void drawStudyWaiting() {
  display.setFont(u8g2_font_wqy12_t_gb2312);
  drawCenter(37, studyCompleted ? "这一轮背完啦~" : "开始背单词啦~");
}

void drawReplyText() {
  display.setFont(u8g2_font_wqy12_t_gb2312);
  int total = (int)replyLines.size();
  if (!total) {
    drawCenter(36, "...");
    return;
  }

  int maxOffset = total > REPLY_VISIBLE_LINES ? total - REPLY_VISIBLE_LINES : 0;
  int offset = replyOffset;
  if (offset < 0) offset = 0;
  if (offset > maxOffset) offset = maxOffset;

  int top = total <= REPLY_VISIBLE_LINES
                ? 16 + (REPLY_VISIBLE_LINES - total) * 7
                : 16;
  for (int i = 0; i < REPLY_VISIBLE_LINES; i++) {
    int idx = offset + i;
    if (idx >= total) break;
    display.drawUTF8(6, top + i * 14, replyLines[idx].c_str());
  }
}

void drawStandbyText() {
  display.setFont(u8g2_font_wqy12_t_gb2312);
  drawCenter(30, "我是小眠，");
  drawCenter(44, "很高兴为你服务~");
}

// 学习模式显示词/释义；AI 模式显示回复文字或待机文字；屏幕常开。
void renderDisplay(bool force = false) {
  uint32_t now = millis();
  if (!force && now - lastRender < 80) return;
  lastRender = now;

  display.clearBuffer();
  display.setDrawColor(1);
  if (studyMode) {
    if (!studyActive) {
      drawStudyWaiting();
    } else if (studyRevealed) {
      drawStudyMeaning();
    } else {
      drawStudyWord();
    }
  } else if (replyActive) {
    drawReplyText();
  } else {
    drawStandbyText();
  }
  display.sendBuffer();
}

void resetStudySession() {
  studyActive = false;
  studyCompleted = false;
  studyRevealed = false;
  studyIndex = 0;
  studyNextScrollAt = 0;
  clearStudyEntry();
}

void enterStudyMode() {
  studyMode = true;
  studyListIndex = defaultListIndex;
  resetStudySession();
  replyActive = false;
  replyOffset = 0;
  replyEndAt = 0;
  replyLines.clear();
  renderDisplay(true);
  Serial0.println("Study mode: ON");
}

void exitStudyMode() {
  studyMode = false;
  studyListIndex = defaultListIndex;
  resetStudySession();
  renderDisplay(true);
  Serial0.println("Study mode: OFF");
}

void toggleStudyMode() {
  if (studyMode) exitStudyMode();
  else enterStudyMode();
}

bool setStudyEntryAt(int listIndex, int index) {
  VocabEntry entry;
  if (!loadVocabEntry(listIndex, index, entry)) return false;
  studyListIndex = listIndex;
  studyIndex = index;
  studyEntry = entry;
  studyRevealed = false;
  studyMeaningLines.clear();
  studyMeaningOffset = 0;
  studyNextScrollAt = 0;
  renderDisplay(true);
  return true;
}

bool startStudySession(int listIndex, int startNumber, String &error) {
  if (!studyMode) {
    error = "请先长按小眠进入背单词模式";
    return false;
  }
  if (!vocabReady || listIndex < 0 || listIndex >= (int)vocabLists.size()) {
    error = "词库还没上传";
    return false;
  }
  const VocabList &list = vocabLists[listIndex];
  if (startNumber < 1) startNumber = 1;
  if (startNumber > list.count) startNumber = list.count;
  VocabEntry entry;
  if (!loadVocabEntry(listIndex, startNumber - 1, entry)) {
    error = "读取词库失败";
    return false;
  }
  studyActive = true;
  studyCompleted = false;
  studyListIndex = listIndex;
  studyIndex = startNumber - 1;
  studyEntry = entry;
  studyRevealed = false;
  studyMeaningLines.clear();
  studyMeaningOffset = 0;
  studyNextScrollAt = 0;
  renderDisplay(true);
  Serial0.printf("Study start: %s #%d %s\n", list.id.c_str(), startNumber,
                 studyEntry.word.c_str());
  return true;
}

bool nextStudyWord() {
  if (!studyMode || !studyActive) return false;
  if (!vocabReady || studyListIndex < 0 || studyListIndex >= (int)vocabLists.size()) return false;
  int nextIndex = studyIndex + 1;
  if (nextIndex >= vocabLists[studyListIndex].count) {
    studyActive = false;
    studyCompleted = true;
    studyRevealed = false;
    studyIndex = 0;
    clearStudyEntry();
    renderDisplay(true);
    Serial0.println("Study round complete");
    return true;
  }
  return setStudyEntryAt(studyListIndex, nextIndex);
}

bool jumpStudyWord(int number) {
  if (!studyMode || !studyActive) return false;
  if (!vocabReady || studyListIndex < 0 || studyListIndex >= (int)vocabLists.size()) return false;
  if (number < 1 || number > vocabLists[studyListIndex].count) return false;
  return setStudyEntryAt(studyListIndex, number - 1);
}

bool stopStudySession() {
  if (!studyMode || !studyActive) return false;
  studyActive = false;
  studyCompleted = false;
  studyRevealed = false;
  studyIndex = 0;
  studyNextScrollAt = 0;
  clearStudyEntry();
  renderDisplay(true);
  return true;
}

bool toggleStudyMeaning() {
  if (!studyMode || !studyActive) return false;
  if (studyRevealed) {
    studyRevealed = false;
    studyMeaningLines.clear();
    studyMeaningOffset = 0;
    studyNextScrollAt = 0;
    renderDisplay(true);
    return true;
  }
  display.setFont(u8g2_font_wqy12_t_gb2312);
  studyMeaningLines = wrapText(studyEntry.meaning, 116, 1000);
  if (studyMeaningLines.empty()) studyMeaningLines.push_back("...");
  studyRevealed = true;
  studyMeaningOffset = 0;
  studyNextScrollAt = millis() + STUDY_SCROLL_FIRST_MS;
  renderDisplay(true);
  return true;
}

void updateStudyScroll() {
  if (!studyMode || !studyActive || !studyRevealed) return;
  int maxOffset = (int)studyMeaningLines.size() - STUDY_VISIBLE_LINES;
  if (maxOffset <= 0 || studyMeaningOffset >= maxOffset) return;
  uint32_t now = millis();
  if ((int32_t)(now - studyNextScrollAt) >= 0) {
    studyMeaningOffset++;
    studyNextScrollAt = now + STUDY_SCROLL_MS;
    renderDisplay(true);
  }
}

int replyMaxOffset() {
  int total = (int)replyLines.size();
  return total > REPLY_VISIBLE_LINES ? total - REPLY_VISIBLE_LINES : 0;
}

void startReplyEndHold() {
  uint32_t now = millis();
  uint32_t until = now + REPLY_END_HOLD_MS;
  uint32_t minimum = replyShowAt + REPLY_MIN_MS;
  replyEndAt = ((int32_t)(until - minimum) < 0) ? minimum : until;
}

void hideReply() {
  if (!replyActive) return;
  replyActive = false;
  replyOffset = 0;
  replyEndAt = 0;
  renderDisplay(true);
}

void showReply(const String &text) {
  display.setFont(u8g2_font_wqy12_t_gb2312);
  replyLines = wrapText(text, 116, 1000);
  if (replyLines.empty()) replyLines.push_back("...");

  uint32_t now = millis();
  replyActive = true;
  replyOffset = 0;
  replyShowAt = now;
  replyNextStepAt = now + REPLY_INITIAL_HOLD_MS;
  replyEndAt = 0;

  if (replyMaxOffset() == 0) startReplyEndHold();
  renderDisplay(true);
}

void updateReplyScroll() {
  if (!replyActive) return;
  uint32_t now = millis();

  int maxOffset = replyMaxOffset();
  if (replyOffset < maxOffset) {
    if ((int32_t)(now - replyNextStepAt) >= 0) {
      replyOffset++;
      if (replyOffset >= maxOffset) {
        startReplyEndHold();
      } else {
        replyNextStepAt = now + REPLY_SCROLL_MS;
      }
    }
  } else {
    if (replyEndAt == 0) startReplyEndHold();
    if ((int32_t)(now - replyEndAt) >= 0) hideReply();
  }
}

bool touchPressed() {
  return digitalRead(PIN_TOUCH) == (TOUCH_ACTIVE_HIGH ? HIGH : LOW);
}

void handleSingleTap() {
  Serial0.println("Touch: single tap");
  if (studyMode) toggleStudyMeaning();
}

void handleDoubleTap() {
  Serial0.println("Touch: double tap");
  if (studyMode) nextStudyWord();
}

void handleLongPress() {
  Serial0.println("Touch: long press");
  toggleStudyMode();
}

void updateTouch() {
  uint32_t now = millis();

  // 第一下松开后超过双击窗口仍未再按：算单击
  if (tapPending && !touchDown && (uint32_t)(now - tapPendingAt) >= TOUCH_DOUBLE_MS) {
    tapPending = false;
    handleSingleTap();
  }

  bool pressed = touchPressed();
  if (pressed != touchDown) {
    if ((uint32_t)(now - touchChangedAt) >= TOUCH_DEBOUNCE_MS) {
      touchChangedAt = now;
      touchDown = pressed;

      if (touchDown) {
        touchDownAt = now;
        touchLongHandled = false;
        if (tapPending) {
          // 第二下开始：取消待判定的单击，等松手后执行双击
          tapPending = false;
          touchSecondTap = true;
        } else {
          touchSecondTap = false;
        }
      } else {
        if (touchLongHandled) {
          touchLongHandled = false;
          touchSecondTap = false;
        } else if (touchSecondTap) {
          touchSecondTap = false;
          handleDoubleTap();
        } else {
          touchSecondTap = false;
          tapPending = true;
          tapPendingAt = now;
        }
      }
    }
  }

  if (touchDown && !touchLongHandled && (uint32_t)(now - touchDownAt) >= TOUCH_LONG_MS) {
    touchLongHandled = true;
    touchSecondTap = false;
    tapPending = false;
    handleLongPress();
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
}

void savePrefs() {
  prefs.putString("ssid", wifiSsid);
  prefs.putString("pass", wifiPass);
  prefs.putString("key", apiKey);
  prefs.putString("model", modelName);
}

void startMDNS() {
  if (mdnsStarted) return;
  if (MDNS.begin("xiaomian")) {
    MDNS.addService("http", "tcp", 80);
    mdnsStarted = true;
    Serial0.println("mDNS: http://xiaomian.local");
  }
}

void setupWiFi() {
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);
  WiFi.setHostname("xiaomian");

  Serial0.printf("STA MAC: %s\n", WiFi.macAddress().c_str());

  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char suffix[5];
  snprintf(suffix, sizeof(suffix), "%02X%02X", mac[4], mac[5]);
  apSsid = String("XiaoMian-") + suffix;

  if (!WiFi.softAP(apSsid.c_str(), AP_PASS)) {
    Serial0.println("AP 启动失败");
  }

  Serial0.printf("AP: %s  password: %s\n", apSsid.c_str(), AP_PASS);
  Serial0.printf("AP IP: %s\n", WiFi.softAPIP().toString().c_str());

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
    Serial0.printf("Connecting to %s ...\n", wifiSsid.c_str());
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
      Serial0.printf("Wi-Fi connected: %s\n", WiFi.localIP().toString().c_str());
      startMDNS();
    } else if (millis() - staStart > 20000UL) {
      staConnecting = false;
      Serial0.println("Wi-Fi connect timeout");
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
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json; charset=utf-8", out);
}

void handleRoot() {
  server.sendHeader("Cache-Control", "no-store");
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
  if (studyMode) {
    JsonDocument d;
    d["ok"] = false;
    d["error"] = "正在背单词，先长按小眠退出";
    sendJson(d, 409);
    return;
  }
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

  // 开始新对话：收掉旧回复，等待时显示待机文字。
  hideReply();
  thinking = true;

  AiResult r = askDeepSeek(text);

  thinking = false;
  if (r.ok) {
    rememberTurn(text, r.text);
    showReply(r.text);
  } else {
    showReply(String("呜…") + r.text);
  }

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

void fillStudyState(JsonDocument &d) {
  d["ok"] = true;
  d["studyMode"] = studyMode;
  d["active"] = studyActive;
  d["completed"] = studyCompleted;
  d["revealed"] = studyRevealed;
  d["ready"] = vocabReady;

  JsonArray lists = d["lists"].to<JsonArray>();
  for (const VocabList &list : vocabLists) {
    JsonObject o = lists.add<JsonObject>();
    o["id"] = list.id;
    o["name"] = list.name;
    o["count"] = list.count;
  }

  int listIdx = studyListIndex;
  if (listIdx < 0 || listIdx >= (int)vocabLists.size()) {
    listIdx = vocabLists.empty() ? -1 : defaultListIndex;
  }
  if (listIdx >= 0) {
    const VocabList &list = vocabLists[listIdx];
    d["listId"] = list.id;
    d["listName"] = list.name;
    d["count"] = list.count;
  } else {
    d["listId"] = "";
    d["listName"] = "";
    d["count"] = 0;
  }

  if (studyActive) {
    d["index"] = studyIndex;
    d["number"] = studyIndex + 1;
    // word 只用于手机系统语音朗读，网页不显示；例句和翻译始终随当前词一起下发
    d["word"] = studyEntry.word;
    d["example"] = studyEntry.example;
    d["exampleZh"] = studyEntry.exampleZh;
  } else {
    d["index"] = -1;
    d["number"] = 0;
  }
}

void handleStudyState() {
  JsonDocument d;
  fillStudyState(d);
  sendJson(d);
}

void handleStudyStart() {
  JsonDocument d;
  JsonDocument req;
  String body = server.arg("plain");
  if (body.length() && deserializeJson(req, body)) {
    d["ok"] = false;
    d["error"] = "请求格式不对";
    sendJson(d, 400);
    return;
  }

  int listIdx = (studyListIndex >= 0 && studyListIndex < (int)vocabLists.size())
                    ? studyListIndex : defaultListIndex;
  if (req["list"].is<const char *>()) {
    String listId = req["list"].as<String>();
    int found = findVocabListIndex(listId);
    if (found < 0) {
      d["ok"] = false;
      d["error"] = "没有这个词书";
      sendJson(d, 404);
      return;
    }
    listIdx = found;
  }
  int start = req["start"] | 1;
  String error;
  if (!startStudySession(listIdx, start, error)) {
    d["ok"] = false;
    d["error"] = error;
    sendJson(d, 409);
    return;
  }
  fillStudyState(d);
  sendJson(d);
}

void handleStudyNext() {
  JsonDocument d;
  if (!studyMode || !studyActive) {
    d["ok"] = false;
    d["error"] = "还没有开始背单词";
    sendJson(d, 409);
    return;
  }
  if (!nextStudyWord()) {
    d["ok"] = false;
    d["error"] = "读取词库失败";
    sendJson(d, 500);
    return;
  }
  fillStudyState(d);
  sendJson(d);
}

void handleStudyJump() {
  JsonDocument d;
  JsonDocument req;
  String body = server.arg("plain");
  if (!body.length() || deserializeJson(req, body)) {
    d["ok"] = false;
    d["error"] = "请求格式不对";
    sendJson(d, 400);
    return;
  }
  if (!studyMode || !studyActive) {
    d["ok"] = false;
    d["error"] = "还没有开始背单词";
    sendJson(d, 409);
    return;
  }
  int number = req["number"] | 0;
  int count = (studyListIndex >= 0 && studyListIndex < (int)vocabLists.size())
                  ? vocabLists[studyListIndex].count : 0;
  if (number < 1 || number > count) {
    d["ok"] = false;
    d["error"] = "序号超出范围";
    sendJson(d, 400);
    return;
  }
  if (!jumpStudyWord(number)) {
    d["ok"] = false;
    d["error"] = "读取词库失败";
    sendJson(d, 500);
    return;
  }
  fillStudyState(d);
  sendJson(d);
}

void handleStudyStop() {
  if (studyMode && studyActive) stopStudySession();
  JsonDocument d;
  fillStudyState(d);
  sendJson(d);
}

void handleStudyLookup() {
  JsonDocument d;
  d["ok"] = true;
  String word = server.arg("word");
  word.trim();

  int listIdx = studyListIndex;
  if (server.hasArg("list")) {
    int found = findVocabListIndex(server.arg("list"));
    if (found >= 0) listIdx = found;
  }
  if (listIdx < 0 || listIdx >= (int)vocabLists.size()) {
    listIdx = vocabLists.empty() ? -1 : defaultListIndex;
  }
  if (listIdx >= 0) {
    d["listId"] = vocabLists[listIdx].id;
    d["listName"] = vocabLists[listIdx].name;
    d["count"] = vocabLists[listIdx].count;
  } else {
    d["listId"] = "";
    d["listName"] = "";
    d["count"] = 0;
  }

  JsonArray matches = d["matches"].to<JsonArray>();
  if (word.length() && vocabReady && listIdx >= 0) {
    const VocabList &list = vocabLists[listIdx];
    if (list.wordsPath.length()) {
      File f = LittleFS.open(list.wordsPath, "r");
      if (f) {
        String q = word;
        q.toLowerCase();
        int idx = 0;
        int exactCaseIdx = -1, exactLowerIdx = -1;
        String exactCaseWord, exactLowerWord;
        std::vector<int> prefixNums;
        std::vector<String> prefixWords;
        while (f.available()) {
          String line = f.readStringUntil('\n');
          line.trim();
          if (!line.length()) continue;
          String low = line;
          low.toLowerCase();
          if (line == word && exactCaseIdx < 0) {
            exactCaseIdx = idx;
            exactCaseWord = line;
          }
          if (low == q && exactLowerIdx < 0) {
            exactLowerIdx = idx;
            exactLowerWord = line;
          }
          if (low != q && low.startsWith(q) && prefixNums.size() < 10) {
            prefixNums.push_back(idx);
            prefixWords.push_back(line);
          }
          idx++;
        }
        f.close();

        auto addMatch = [&](int matchIdx, const String &matchWord) {
          JsonObject m = matches.add<JsonObject>();
          m["number"] = matchIdx + 1;
          m["word"] = matchWord;
        };
        if (exactCaseIdx >= 0) addMatch(exactCaseIdx, exactCaseWord);
        else if (exactLowerIdx >= 0) addMatch(exactLowerIdx, exactLowerWord);
        for (size_t i = 0; i < prefixNums.size() && matches.size() < 10; i++) {
          addMatch(prefixNums[i], prefixWords[i]);
        }
      }
    }
  }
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
  server.on("/api/study/state", HTTP_GET, handleStudyState);
  server.on("/api/study/start", HTTP_POST, handleStudyStart);
  server.on("/api/study/next", HTTP_POST, handleStudyNext);
  server.on("/api/study/jump", HTTP_POST, handleStudyJump);
  server.on("/api/study/stop", HTTP_POST, handleStudyStop);
  server.on("/api/study/lookup", HTTP_GET, handleStudyLookup);

  server.onNotFound([]() {
    server.send(404, "text/plain; charset=utf-8", "not found");
  });

  server.begin();
  Serial0.println("HTTP server started on port 80");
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
  Serial0.begin(115200);
  delay(100);

  disableLoopWDT();

  pinMode(PIN_TOUCH, INPUT);
  loadPrefs();

  Serial0.println();
  Serial0.println("XiaoMian booting...");
  Serial0.printf("PSRAM free: %u bytes\n", ESP.getFreePsram());

  Wire.setPins(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.begin();
  Wire.setClock(400000);

  uint8_t oledAddr = detectOledAddress();
  display.setI2CAddress(oledAddr << 1);
  bool oledOk = display.begin();
  Serial0.printf("OLED addr=0x%02X begin=%s\n", oledAddr, oledOk ? "ok" : "failed");
  display.setPowerSave(0);

  // 插电常开：不再读取 NVS 电源状态，也不进入深度睡眠
  loadVocabMeta();
  setupWiFi();
  setupServer();

  replyActive = false;
  replyOffset = 0;
  replyEndAt = 0;
  studyMode = false;
  resetStudySession();

  // 上电时如果手正按着触摸，忽略这一次按住，等松手后重新识别
  touchDown = touchPressed();
  touchLongHandled = touchDown;
  touchSecondTap = false;
  tapPending = false;
  touchDownAt = millis();
  touchChangedAt = millis();

  renderDisplay(true);  // 开机默认显示待机文字

  Serial0.printf("Free heap: %u  PSRAM free: %u\n", ESP.getFreeHeap(), ESP.getFreePsram());
}

void loop() {
  server.handleClient();
  updateWiFi();
  updateTime();
  updateTouch();
  updateReplyScroll();
  updateStudyScroll();

  renderDisplay();
  delay(1);
}
