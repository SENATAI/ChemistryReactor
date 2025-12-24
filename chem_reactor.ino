// Пины датчиков жидкости
const int LIQUID_SENSOR_1 = A0; // белый - второй по высоте
const int LIQUID_SENSOR_2 = A1; // красный - самый верхний
const int LIQUID_SENSOR_3 = A2; // прозрачный - самый нижний

// Пин pH-метра
const int PH_PIN = A3;

// Пин пищалки
const int BUZZER_PIN = 7;

// Пины насосов
const int PUMP_ACID = 4;      // белый - подача кислоты
const int PUMP_DRAIN = 3;     // прозрачный - откачка раствора
const int PUMP_ALKALI = 2;    // красный - подача щёлочи

// Состояния системы
enum SystemState {
  STATE_STARTUP_DELAY,        // Задержка 5 секунд после включения
  STATE_FILL_ACID,            // Заполнение кислотой (PUMP_ACID)
  STATE_ADD_ALKALI,           // Добавление щёлочи (PUMP_ALKALI) до pH=7.10
  STATE_WAIT_AFTER_PH,        // Задержка 5 секунд после достижения pH
  STATE_DRAIN,                // Опорожнение (PUMP_DRAIN)
  STATE_DELAY_AFTER_DRAIN     // Задержка после опорожнения
};

enum AlkaliState {
  ALKALI_PUMP_ON,    // 1 сек залив
  ALKALI_WAIT,       // 5 сек ожидание
  ALKALI_MEASURE     // 1 сек измерение pH
};

AlkaliState alkaliState = ALKALI_PUMP_ON;

SystemState currentState = STATE_STARTUP_DELAY; // Начинаем с задержки запуска
unsigned long stateTimer = 0;
unsigned long phPrintTimer = 0;
const long STARTUP_DELAY = 5000;
const long PH_TARGET = 710;
const long WAIT_AFTER_PH = 5000;
const long DELAY_AFTER_DRAIN = 20000;
const long PH_PRINT_INTERVAL = 1000;
float current_pH = 0.0;

// --- Дискретная подача щёлочи ---
unsigned long alkaliPumpTimer = 0;
bool alkaliPumpState = false;

const unsigned long ALKALI_PUMP_ON_TIME  = 1000;
const unsigned long ALKALI_PUMP_OFF_TIME = 5000;

bool allowPhCheck = false;

unsigned long phAvgTimer = 0;
float phSum = 0.0;
int phCount = 0;
bool phAveraging = false;

// === ФУНКЦИЯ ВОСПРОИЗВЕДЕНИЯ МЕЛОДИИ ===
void playWarningMelody() {
  // Простая мелодия предупреждения (3 ноты)
  tone(BUZZER_PIN, 1000, 200); // 1000 Hz, 200 мс
  delay(250);
  tone(BUZZER_PIN, 1200, 200); // 1200 Hz, 200 мс
  delay(250);
  tone(BUZZER_PIN, 1000, 200); // 1000 Hz, 200 мс
  delay(250);
  noTone(BUZZER_PIN); // Выключаем звук
}

void setup() {
  // Настраиваем пины датчиков как ВХОДЫ
  pinMode(LIQUID_SENSOR_1, INPUT);
  pinMode(LIQUID_SENSOR_2, INPUT);
  pinMode(LIQUID_SENSOR_3, INPUT);
  
  // Настраиваем пин пищалки как ВЫХОД
  pinMode(BUZZER_PIN, OUTPUT);
  
  // Настраиваем пины насосов как ВЫХОДЫ
  pinMode(PUMP_ACID, OUTPUT);
  pinMode(PUMP_DRAIN, OUTPUT);
  pinMode(PUMP_ALKALI, OUTPUT);
  
  // Изначально все насосы ВЫКЛЮЧЕНЫ
  stopAllPumps();
  
  // Включаем последовательный порт
  Serial.begin(9600);
  Serial.println(F("\n=== СИСТЕМА ЗАПУЩЕНА ==="));
  Serial.println(F("ЛОГИКА РАБОТЫ:"));
  Serial.println(F("1. Задержка 5 секунд после включения"));
  Serial.println(F("2. Заполнение кислотой до срабатывания датчиков A0 и A2"));
  Serial.println(F("3. Добавление щёлочи до достижения pH = 7.10"));
  Serial.println(F("4. ЗАДЕРЖКА 5 СЕКУНД после достижения pH"));
  Serial.println(F("5. Опорожнение до срабатывания всех датчиков"));
  Serial.println(F("6. ЗАДЕРЖКА 20 СЕКУНД после опорожнения"));
  Serial.println(F("\n[ОЖИДАНИЕ] Начальная задержка 5 секунд..."));
  
  // Запускаем таймер начальной задержки
  stateTimer = millis();
}

void loop() {
  // === 1. Считываем текущие значения датчиков ===
  int sensor1 = digitalRead(LIQUID_SENSOR_1); // A0
  int sensor2 = digitalRead(LIQUID_SENSOR_2); // A1
  int sensor3 = digitalRead(LIQUID_SENSOR_3); // A2

  // === 2. Считываем и вычисляем pH КАЖДЫЙ ЦИКЛ ===
  int phValue = analogRead(PH_PIN);
  float voltage = phValue * (5.0 / 1023.0);
  
  current_pH = 12 + (2.5 - voltage) * 2.8;
  current_pH = max(0.0, min(14.0, current_pH));
  
  // Выводим pH каждую секунду
  if (millis() - phPrintTimer >= PH_PRINT_INTERVAL) {
    phPrintTimer = millis();
    Serial.print(F("[pH] "));
    Serial.println(current_pH, 2);
  }

  // === 3. Основная логика состояний ===
  unsigned long currentMillis = millis();
  
  switch (currentState) {
    // СОСТОЯНИЕ 0: НАЧАЛЬНАЯ ЗАДЕРЖКА 5 СЕКУНД
    case STATE_STARTUP_DELAY:
      stopAllPumps();
      
      if (currentMillis - stateTimer >= STARTUP_DELAY) {
        currentState = STATE_FILL_ACID;
        Serial.println(F("[LOG] Начальная задержка завершена"));
        Serial.println(F("[LOG] Состояние: ЗАПОЛНЕНИЕ КИСЛОТОЙ"));
      }
      break;
      
    // СОСТОЯНИЕ 1: ЗАПОЛНЕНИЕ КИСЛОТОЙ (PUMP_ACID)
    case STATE_FILL_ACID:
      digitalWrite(PUMP_ACID, HIGH);
      digitalWrite(PUMP_DRAIN, LOW);
      digitalWrite(PUMP_ALKALI, LOW);
      
      if (sensor1 == HIGH && sensor3 == HIGH) {
        digitalWrite(PUMP_ACID, LOW);
        Serial.println(F("[LOG] start_stirrer"));
        alkaliPumpState = true;
        alkaliState = ALKALI_PUMP_ON;
        alkaliPumpTimer = millis();
        digitalWrite(PUMP_ALKALI, HIGH);
        currentState = STATE_ADD_ALKALI;
        Serial.println(F("[LOG] Состояние: ДОБАВЛЕНИЕ ЩЁЛОЧИ ДО pH=7.10"));
      }
      break;

    // СОСТОЯНИЕ 2: ДОБАВЛЕНИЕ ЩЁЛОЧИ ДО pH=7.10
    case STATE_ADD_ALKALI: {
      digitalWrite(PUMP_ACID, LOW);
      digitalWrite(PUMP_DRAIN, LOW);
    
      switch (alkaliState) {
        case ALKALI_PUMP_ON:
          digitalWrite(PUMP_ALKALI, HIGH);
    
          if (currentMillis - alkaliPumpTimer >= ALKALI_PUMP_ON_TIME) {
            digitalWrite(PUMP_ALKALI, LOW);
            alkaliPumpTimer = currentMillis;
            alkaliState = ALKALI_WAIT;
            Serial.println(F("[LOG] Залив завершён, ожидание 5 сек"));
          }
          break;
    
        case ALKALI_WAIT:
          if (currentMillis - alkaliPumpTimer >= ALKALI_PUMP_OFF_TIME) {
            alkaliPumpTimer = currentMillis;
            phSum = 0.0;
            phCount = 0;
            alkaliState = ALKALI_MEASURE;
            Serial.println(F("[LOG] Начинаем измерение pH (1 сек)"));
          }
          break;
    
        case ALKALI_MEASURE:
          phSum += current_pH;
          phCount++;
    
          if (currentMillis - alkaliPumpTimer >= 1000) {
            float phAvg = phSum / phCount;
            int phAvgInt = static_cast<int>(phAvg * 100);
    
            Serial.print(F("[LOG] Средний pH = "));
            Serial.println(phAvg, 2);
    
            bool levelReached = (sensor1 == HIGH && sensor2 == HIGH && sensor3 == HIGH);
            bool phReached = phAvgInt >= PH_TARGET;
    
            if (levelReached || phReached) {
              digitalWrite(PUMP_ALKALI, LOW);
              stateTimer = currentMillis;
              currentState = STATE_WAIT_AFTER_PH;
    
              if (levelReached) {
                Serial.print(F("[LOG] Достигнут предел высоты стакана, pH = "));
                // ВОСПРОИЗВОДИМ МЕЛОДИЮ ПРИ ПЕРЕПОЛНЕНИИ
                playWarningMelody();
              }
              else {
                Serial.print(F("[LOG] Достигнуто условие, pH = "));
              }
    
              Serial.println(phAvg, 2);
              Serial.println(F(" → Начинаем 5-секундную задержку"));
            }
            else {
              alkaliPumpTimer = currentMillis;
              alkaliState = ALKALI_PUMP_ON;
              Serial.println(F("[LOG] pH вне диапазона, новый залив"));
            }
          }
          break;
      }
      break;
    }

    // СОСТОЯНИЕ 3: ЗАДЕРЖКА 5 СЕКУНД ПОСЛЕ ДОСТИЖЕНИЯ pH
    case STATE_WAIT_AFTER_PH:
      stopAllPumps();
      
      if (currentMillis - stateTimer >= WAIT_AFTER_PH) {
        Serial.println(F("[LOG] stop_stirrer"));
        currentState = STATE_DRAIN;
        Serial.println(F("[LOG] Состояние: ОПОРОЖНЕНИЕ"));
      }
      break;

    // СОСТОЯНИЕ 4: ОПОРОЖНЕНИЕ (PUMP_DRAIN)
    case STATE_DRAIN:
      digitalWrite(PUMP_DRAIN, HIGH);
      digitalWrite(PUMP_ACID, LOW);
      digitalWrite(PUMP_ALKALI, LOW);
      
      if (sensor1 == LOW && sensor2 == LOW && sensor3 == LOW) {
        digitalWrite(PUMP_DRAIN, LOW);
        stateTimer = currentMillis;
        currentState = STATE_DELAY_AFTER_DRAIN;
        Serial.println(F("[LOG] Состояние: ЗАДЕРЖКА ПОСЛЕ ОПОРОЖНЕНИЯ (20 сек)"));
      }
      break;
      
    // СОСТОЯНИЕ 5: ЗАДЕРЖКА ПОСЛЕ ОПОРОЖНЕНИЯ
    case STATE_DELAY_AFTER_DRAIN:
      stopAllPumps();
      
      if (currentMillis - stateTimer >= DELAY_AFTER_DRAIN) {
        currentState = STATE_FILL_ACID;
        Serial.println(F("[LOG] Состояние: ЗАПОЛНЕНИЕ КИСЛОТОЙ"));
      }
      break;
  }
  
  // === 4. Выводим отладочную информацию (каждые 500 мс) ===
  static unsigned long lastDebugPrint = 0;
  if (currentMillis - lastDebugPrint >= 500) {
    lastDebugPrint = currentMillis;
    Serial.print(F("[DEBUG] Датчики: A0="));
    Serial.print(sensor1);
    Serial.print(F(" A1="));
    Serial.print(sensor2);
    Serial.print(F(" A2="));
    Serial.print(sensor3);
    Serial.print(F(" | pH="));
    Serial.print(current_pH, 2);
    Serial.print(F(" | Состояние: "));
    
    switch (currentState) {
      case STATE_STARTUP_DELAY: Serial.print(F("НАЧАЛЬНАЯ ЗАДЕРЖКА")); break;
      case STATE_FILL_ACID: Serial.print(F("ЗАПОЛНЕНИЕ КИСЛОТОЙ")); break;
      case STATE_ADD_ALKALI: Serial.print(F("ЩЁЛОЧЬ ДО pH=7.10")); break;
      case STATE_WAIT_AFTER_PH: Serial.print(F("ЗАДЕРЖКА ПОСЛЕ pH")); break;
      case STATE_DRAIN: Serial.print(F("ОПОРОЖНЕНИЕ")); break;
      case STATE_DELAY_AFTER_DRAIN: Serial.print(F("ЗАДЕРЖКА ПОСЛЕ СЛИВА")); break;
    }
    Serial.println();
  }
}

// === ФУНКЦИЯ ОСТАНОВКИ ВСЕХ НАСОСОВ ===
void stopAllPumps() {
  digitalWrite(PUMP_ACID, LOW);
  digitalWrite(PUMP_DRAIN, LOW);
  digitalWrite(PUMP_ALKALI, LOW);
}
