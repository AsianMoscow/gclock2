#include <ESP8266WiFi.h>
#include <ArduinoOTA.h>
#include <time.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <DHT.h>

// ===== Конфигурация пинов =====
#define DHTPIN     D6
#define DHTTYPE    DHT11
#define TFT_CS     D8
#define TFT_DC     D3
#define TFT_RST    D2
#define LED_PIN    D4

// ===== Константы =====
#define SCREEN_W   320
#define SCREEN_H   240

// ===== ЦВЕТА ДИСПЛЕЯ (RGB565) =====
const uint16_t UI_RED_SWAPPED    = 0x001F;
const uint16_t UI_GREEN          = 0x07E0;
const uint16_t UI_BLUE_SWAPPED   = 0xF800;

// Составляем остальные цвета из этих базовых:
const uint16_t UI_BLACK  = 0x0000;
const uint16_t UI_WHITE  = UI_RED_SWAPPED | UI_GREEN | UI_BLUE_SWAPPED;
const uint16_t UI_YELLOW = UI_RED_SWAPPED | UI_GREEN;
const uint16_t UI_CYAN   = UI_GREEN | UI_BLUE_SWAPPED;
const uint16_t UI_MAGENTA = UI_RED_SWAPPED | UI_BLUE_SWAPPED;
const uint16_t UI_ORANGE = 0x041F;
const uint16_t UI_LIGHT_BLUE = 0x867F;
const uint16_t UI_LIGHT_GREEN = 0x87E0;

// ===== WiFi =====
const char* ssid = "iot";
const char* pass = "12345678";

// ===== Time =====
const long gmtOffset_sec = 3 * 3600;
const int daylightOffset_sec = 0;
const time_t WAR_START = 1645660800; // 2022-02-24 00:00 UTC

// ===== Объекты =====
DHT dht(DHTPIN, DHTTYPE);
Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RST);

// ===== Глобальные переменные =====
uint8_t lastMinute = 255;
uint32_t lastDHT = 0;
bool wifiConnected = false;
bool started = false;
bool ledState = false;

// ===== Прототипы функций =====
void drawStatic();
void drawLargeTime(uint8_t hour, uint8_t min);
void drawDate(uint8_t day, uint8_t mon, uint16_t year, uint8_t wd);
void drawWarDays(time_t now);
void drawDHTData();
void drawStatus(const char* text);
void updateLED(uint8_t hour);
uint8_t calcWeekday(uint8_t d, uint8_t m, uint16_t y);

// ===== SETUP =====
void setup() {
  Serial.begin(115200);
  Serial.println("\nStarting...");
  
  // Инициализация TFT
  tft.init(SCREEN_H, SCREEN_W);
  tft.setRotation(1);
  tft.invertDisplay(false);
  tft.fillScreen(UI_BLACK);
  
  // Инициализация DHT с задержкой
  Serial.println("Initializing DHT...");
  dht.begin();
  delay(2000); // Даем DHT время на инициализацию
  
  // Настройка пина для LED ленты
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  
  // Настройка OTA
  ArduinoOTA.setHostname("ESP8266-TFT");
  ArduinoOTA.onStart([]() {
    tft.fillScreen(UI_BLACK);
    tft.setTextColor(UI_WHITE);
    tft.setTextSize(2);
    tft.setCursor(40, 100);
    tft.print("OTA Update");
  });
  ArduinoOTA.begin();
  
  // Подключение к WiFi
  drawStatus("Connecting WiFi...");
  Serial.print("Connecting to WiFi");
  WiFi.begin(ssid, pass);
  
  uint32_t wifiTimeout = millis() + 10000;
  while (WiFi.status() != WL_CONNECTED) {
    ArduinoOTA.handle();
    if (millis() > wifiTimeout) break;
    Serial.print(".");
    delay(500);
  }
  Serial.println();
  
  if (WiFi.status() == WL_CONNECTED) {
    wifiConnected = true;
    Serial.println("WiFi connected!");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
    
    // Синхронизация времени
    configTime(gmtOffset_sec, daylightOffset_sec, "pool.ntp.org", "time.google.com");
    Serial.println("Syncing time...");
    
    uint32_t timeStart = millis();
    while (time(nullptr) < 1000000000 && millis() - timeStart < 5000) {
      delay(200);
    }
    
    time_t now = time(nullptr);
    Serial.print("Current time: ");
    Serial.println(ctime(&now));
  } else {
    Serial.println("WiFi failed!");
    drawStatus("WiFi Failed");
    delay(1000);
  }
  
  // Инициализация экрана
  drawStatic();
  started = true;
  Serial.println("Setup complete");
}

// ===== LOOP =====
void loop() {
  ArduinoOTA.handle();
  if (!started) return;
  
  time_t now = time(nullptr);
  
  // Получение текущего времени
  uint8_t hour, min, day, mon, wday;
  uint16_t year;
  
  if (wifiConnected && now > 1000000000) {
    tm* tmInfo = localtime(&now);
    hour = tmInfo->tm_hour;
    min = tmInfo->tm_min;
    day = tmInfo->tm_mday;
    mon = tmInfo->tm_mon + 1;
    year = tmInfo->tm_year + 1900;
    wday = (tmInfo->tm_wday + 6) % 7;
  } else {
    // Резервное время
    hour = 5;
    min = 0;
    day = 24;
    mon = 2;
    year = 2022;
    wday = calcWeekday(day, mon, year);
  }
  
  // Обновление LED ленты
  updateLED(hour);
  
  // Обновление минут
  if (min != lastMinute) {
    lastMinute = min;
    drawLargeTime(hour, min);
    drawDate(day, mon, year, wday);
    drawWarDays(now);
  }
  
  // Обновление DHT каждые 10 секунд
  if (millis() - lastDHT > 10000) {
    lastDHT = millis();
    drawDHTData();
  }
  
  delay(100);
}

// ===== РИСОВАНИЕ НА ДИСПЛЕЕ =====
void drawStatic() {
  tft.fillScreen(UI_BLACK);
}

void drawLargeTime(uint8_t hour, uint8_t min) {
  char buffer[6];
  sprintf(buffer, "%02d:%02d", hour, min);
  
  // Очищаем область часов (верх экрана)
  tft.fillRect(0, 0, SCREEN_W, 120, UI_BLACK);
  
  // Рисуем крупные часы (размер 8)
  tft.setTextSize(8);
  tft.setTextColor(UI_CYAN);
  
  // Центрирование текста
  int16_t textX, textY;
  uint16_t textW, textH;
  tft.getTextBounds(buffer, 0, 0, &textX, &textY, &textW, &textH);
  tft.setCursor((SCREEN_W - textW) / 2, 30);
  tft.print(buffer);
}

void drawDate(uint8_t day, uint8_t mon, uint16_t year, uint8_t wday) {
  const char* weekdays[] = {"MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"};
  
  // Очищаем область даты (120-160px от верха)
  tft.fillRect(0, 120, SCREEN_W, 40, UI_BLACK);
  
  // Рисуем день недели (размер 2)
  tft.setTextSize(2);
  tft.setTextColor((wday >= 5) ? UI_RED_SWAPPED : UI_GREEN);
  tft.setCursor(10, 125);
  tft.print(weekdays[wday]);
  
  // Рисуем дату (размер 2)
  tft.setTextColor(UI_YELLOW);
  
  // Вычисляем ширину даты для правильного позиционирования
  char dateBuf[16];
  sprintf(dateBuf, "%02d.%02d.%04d", day, mon, year);
  
  int16_t textX, textY;
  uint16_t textW, textH;
  tft.getTextBounds(dateBuf, 0, 0, &textX, &textY, &textW, &textH);
  tft.setCursor(SCREEN_W - textW - 10, 125);
  tft.print(dateBuf);
}

void drawWarDays(time_t now) {
  if (now < WAR_START) {
    // Если время не синхронизировано, показываем 1 день
    tft.fillRect(0, 160, SCREEN_W, 40, UI_BLACK);
    tft.setTextSize(3);
    tft.setTextColor(UI_ORANGE);
    tft.setCursor(10, 165);
    tft.print("DAY: 1");
    return;
  }
  
  // Рассчитываем дни с 24.02.2022 + 1
  uint32_t days = (now - WAR_START) / 86400 + 1;
  
  // Очищаем область счетчика дней (160-200px от верха)
  tft.fillRect(0, 160, SCREEN_W, 40, UI_BLACK);
  
  tft.setTextSize(3);
  tft.setTextColor(UI_ORANGE);
  
  // Формируем и центрируем текст
  char buf[16];
  sprintf(buf, "DAY: %lu", days);
  
  int16_t textX, textY;
  uint16_t textW, textH;
  tft.getTextBounds(buf, 0, 0, &textX, &textY, &textW, &textH);
  tft.setCursor((SCREEN_W - textW) / 2, 165);
  tft.print(buf);
}

void drawDHTData() {
  // Читаем данные с DHT
  float humidity = dht.readHumidity();
  float temperature = dht.readTemperature();
  
  Serial.print("DHT Read - Temp: ");
  Serial.print(temperature);
  Serial.print("C, Hum: ");
  Serial.print(humidity);
  Serial.println("%");
  
  // Очищаем область DHT (200-240px от верха)
  tft.fillRect(0, 200, SCREEN_W, 40, UI_BLACK);
  
  if (isnan(humidity) || isnan(temperature)) {
    Serial.println("DHT read failed!");
    tft.setTextSize(2);
    tft.setTextColor(UI_RED_SWAPPED);
    tft.setCursor(80, 210);
    tft.print("DHT ERROR");
    return;
  }
  
  // Температура - слева (размер 3)
  tft.setTextSize(3);
  
  // Цвет температуры в зависимости от значения
  if (temperature < 10) {
    tft.setTextColor(UI_BLUE_SWAPPED);
  } else if (temperature > 25) {
    tft.setTextColor(UI_RED_SWAPPED);
  } else {
    tft.setTextColor(UI_LIGHT_GREEN);
  }
  
  char tempBuf[16];
  sprintf(tempBuf, "%.1fC", temperature);
  tft.setCursor(10, 205);
  tft.print(tempBuf);
  
  // Влажность - справа (размер 3)
  tft.setTextColor(UI_CYAN);
  
  char humBuf[16];
  sprintf(humBuf, "%.0f%%", humidity);
  
  // Вычисляем ширину для выравнивания по правому краю
  int16_t textX, textY;
  uint16_t textW, textH;
  tft.getTextBounds(humBuf, 0, 0, &textX, &textY, &textW, &textH);
  tft.setCursor(SCREEN_W - textW - 10, 205);
  tft.print(humBuf);
}

void drawStatus(const char* text) {
  tft.fillScreen(UI_BLACK);
  tft.setTextSize(2);
  tft.setTextColor(UI_WHITE);
  tft.setCursor(20, 100);
  tft.print(text);
}

// ===== УПРАВЛЕНИЕ LED ЛЕНТОЙ =====
void updateLED(uint8_t hour) {
  bool shouldBeOn = (hour >= 18 || hour < 6);
  
  if (shouldBeOn != ledState) {
    ledState = shouldBeOn;
    if (ledState) {
      Serial.println("LED ON (18:00-6:00)");
      analogWrite(LED_PIN, 255); // Теплый белый
    } else {
      Serial.println("LED OFF");
      analogWrite(LED_PIN, 0);
    }
  }
}

// ===== ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ =====
uint8_t calcWeekday(uint8_t d, uint8_t m, uint16_t y) {
  if (m < 3) {
    m += 12;
    y--;
  }
  uint16_t K = y % 100;
  uint16_t J = y / 100;
  uint8_t h = (d + (13 * (m + 1)) / 5 + K + K / 4 + J / 4 + 5 * J) % 7;
  return (h + 5) % 7;
}