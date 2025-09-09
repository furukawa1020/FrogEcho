/**
 * M5 Atom Echo カエル鳴き声システム
 * 
 * WAV音源をI2S経由で再生し、個体差シミュレーションとLED同期を実現
 * 
 * 作成日: 2024年1月
 * 対象ハードウェア: M5 Atom Echo (ESP32-PICO-D4)
 */

#include <Arduino.h>
#include <M5Atom.h>
#include <FastLED.h>
#include <SPIFFS.h>
#include <driver/i2s.h>
#include <esp_now.h>
#include <WiFi.h>
#include "config.h"

// === 構造体定義 ===

// ESP-NOW同期フレーム（将来拡張用）
struct SyncFrame {
    uint64_t beat_ts_ms;  // 拍のタイムスタンプ
    uint16_t bpm_x10;     // BPM * 10
    uint8_t mode;         // 発声モード
    uint8_t crowd;        // 群衆密度
    uint16_t seed;        // 乱数シード
};

// 発声モード
enum VoiceMode {
    SOLO = 0,    // 単独発声 (確率: 0.05)
    CALL = 1,    // 呼びかけ (確率: 0.25)  
    CHORUS = 2   // 合唱 (確率: 0.60)
};

// ADSR エンベロープ状態
enum ADSRState {
    IDLE,
    ATTACK,
    DECAY,
    SUSTAIN,
    RELEASE
};

// === グローバル変数 ===

// LED制御
CRGB leds[LED_COUNT];

// 発声制御パラメータ
VoiceMode currentMode = SOLO;
int pitchCents = 0;           // -500 ～ +500 cents
uint8_t crowd = 128;          // 0-255 群衆密度
float shyness = 0.5f;         // 0.2-0.8 個体の内向性（起動時ランダム）
uint16_t minGapMs = 800;      // 300-1200ms 発声間隔

// 音源管理
String soundFiles[] = SOUND_FILE_NAMES;
int currentSoundFile = -1;  // -1 = ランダム選択, 0-2 = 固定選択
bool multiSoundMode = true;  // 複数音源モード
bool soundFileFlags[MAX_SOUND_FILES] = {true, true, true};  // どの音源を使用するか

// タイミング制御
unsigned long lastVoiceTime = 0;
unsigned long nextVoiceCheck = 0;

// ADSR LED制御
ADSRState adsrState = IDLE;
unsigned long adsrStartTime = 0;
uint8_t currentBrightness = 0;

// I2S設定
bool i2sInitialized = false;
bool audioPlaying = false;

// デバッグ情報
unsigned long statusLastPrint = 0;

// === 基本確率テーブル ===
const float BASE_VOICE_PROBABILITY[] = {
    0.05f,  // SOLO
    0.25f,  // CALL
    0.60f   // CHORUS
};

// === ADSR設定（LED用、ミリ秒） ===
const uint16_t ADSR_ATTACK_MS = 50;
const uint16_t ADSR_DECAY_MS = 100;
const uint16_t ADSR_SUSTAIN_MS = 200;
const uint16_t ADSR_RELEASE_MS = 150;
const uint8_t ADSR_SUSTAIN_LEVEL = 180;  // 0-255

// === 関数プロトタイプ ===
void initI2S();
void initLED();
void initSPIFFS();
void initESPNOW();
void processSerialCommands();
void updateVoiceTiming();
void updateLED();
void playRandomSound();
void playWAVFile(const String& filename);
float calculateVoiceProbability();
void triggerVoice();
void printStatus();
void onESPNowReceive(const uint8_t *mac, const uint8_t *data, int len);
float centsToSampleRateMultiplier(int cents);

// === セットアップ ===
void setup() {
    Serial.begin(SERIAL_BAUD);
    delay(1000);
    
    Serial.println("\n=== M5 Atom Echo カエル鳴き声システム ===");
    Serial.println("初期化中...");
    
    // M5Atom初期化
    M5.begin(true, false, true);  // SerialEnable, I2CEnable, DisplayEnable
    
    // 個体差パラメータをランダム設定
    randomSeed(analogRead(0) + esp_random());
    shyness = random(20, 81) / 100.0f;  // 0.2 ～ 0.8
    minGapMs = random(MIN_GAP_MS_MIN, MIN_GAP_MS_MAX + 1);
    
    // 各サブシステム初期化
    initSPIFFS();
    initI2S();
    initLED();
    initESPNOW();
    
    // 初期状態表示
    printStatus();
    
    Serial.println("初期化完了！コマンド待機中...");
    Serial.println("使用可能コマンド: mode, pitch, crowd, minGap, file, list, status");
}

// === メインループ ===
void loop() {
    M5.update();
    
    processSerialCommands();
    updateVoiceTiming();
    updateLED();
    
    // 定期的なステータス表示（デバッグ用）
    if (millis() - statusLastPrint > 30000) {  // 30秒ごと
        printStatus();
        statusLastPrint = millis();
    }
    
    delay(10);  // CPU負荷軽減
}

// === SPIFFS初期化 ===
void initSPIFFS() {
    Serial.print("SPIFFS初期化中...");
    if (!SPIFFS.begin(true)) {
        Serial.println("SPIFFS初期化失敗！");
        return;
    }
    Serial.println("OK");
    
    // 音源ファイル確認
    Serial.println("音源ファイル確認:");
    for (int i = 0; i < MAX_SOUND_FILES; i++) {
        String path = "/sounds/" + soundFiles[i];
        if (SPIFFS.exists(path)) {
            File file = SPIFFS.open(path);
            Serial.printf("  ✓ %s (%d bytes)\n", soundFiles[i].c_str(), file.size());
            file.close();
        } else {
            Serial.printf("  ✗ %s (見つかりません)\n", soundFiles[i].c_str());
        }
    }
}

// === I2S初期化 ===
void initI2S() {
    Serial.print("I2S初期化中...");
    
    // I2S設定
    i2s_config_t i2s_config = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate = I2S_SAMPLE_RATE,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,  // ステレオ形式
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 8,
        .dma_buf_len = 512,
        .use_apll = false,
        .tx_desc_auto_clear = true,
        .fixed_mclk = 0
    };
    
    i2s_pin_config_t pin_config = {
        .bck_io_num = I2S_BCLK_PIN,
        .ws_io_num = I2S_LRCK_PIN,
        .data_out_num = I2S_DOUT_PIN,
        .data_in_num = I2S_PIN_NO_CHANGE
    };
    
    esp_err_t err = i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);
    if (err != ESP_OK) {
        Serial.printf("I2Sドライバインストール失敗: %s\n", esp_err_to_name(err));
        return;
    }
    
    err = i2s_set_pin(I2S_NUM_0, &pin_config);
    if (err != ESP_OK) {
        Serial.printf("I2Sピン設定失敗: %s\n", esp_err_to_name(err));
        return;
    }
    
    i2sInitialized = true;
    
    // アンプイネーブルピンを有効化
    pinMode(SPK_AMP_EN_PIN, OUTPUT);
    digitalWrite(SPK_AMP_EN_PIN, HIGH);
    delay(100);  // アンプの安定化待ち
    
    Serial.println("OK");
}

// === LED初期化 ===
void initLED() {
    Serial.print("LED初期化中...");
    FastLED.addLeds<WS2812, LED_PIN, GRB>(leds, LED_COUNT);
    FastLED.setBrightness(LED_BRIGHTNESS);
    
    // 初期化確認のため短時間点灯
    leds[0] = CRGB::Green;
    FastLED.show();
    delay(500);
    leds[0] = CRGB::Black;
    FastLED.show();
    
    Serial.println("OK");
}

// === ESP-NOW初期化（将来拡張用） ===
void initESPNOW() {
    Serial.print("ESP-NOW初期化中...");
    
    WiFi.mode(WIFI_STA);
    if (esp_now_init() != ESP_OK) {
        Serial.println("ESP-NOW初期化失敗");
        return;
    }
    
    esp_now_register_recv_cb(onESPNowReceive);
    Serial.println("OK");
}

// === シリアルコマンド処理 ===
void processSerialCommands() {
    if (!Serial.available()) return;
    
    String command = Serial.readStringUntil('\n');
    command.trim();
    
    if (command.startsWith("mode ")) {
        String modeStr = command.substring(5);
        modeStr.toUpperCase();
        
        if (modeStr == "SOLO") {
            currentMode = SOLO;
            Serial.println("モード変更: SOLO (確率 0.05)");
        } else if (modeStr == "CALL") {
            currentMode = CALL;
            Serial.println("モード変更: CALL (確率 0.25)");
        } else if (modeStr == "CHORUS") {
            currentMode = CHORUS;
            Serial.println("モード変更: CHORUS (確率 0.60)");
        } else {
            Serial.println("エラー: 無効なモード。SOLO, CALL, CHORUS のいずれかを指定してください。");
        }
        
    } else if (command.startsWith("pitch ")) {
        int cents = command.substring(6).toInt();
        if (cents >= PITCH_CENTS_MIN && cents <= PITCH_CENTS_MAX) {
            pitchCents = cents;
            Serial.printf("ピッチ変更: %d cents\n", pitchCents);
        } else {
            Serial.printf("エラー: ピッチは %d ～ %d の範囲で指定してください。\n", 
                         PITCH_CENTS_MIN, PITCH_CENTS_MAX);
        }
        
    } else if (command.startsWith("crowd ")) {
        int crowdVal = command.substring(6).toInt();
        if (crowdVal >= 0 && crowdVal <= 255) {
            crowd = crowdVal;
            Serial.printf("群衆密度変更: %d\n", crowd);
        } else {
            Serial.println("エラー: crowd は 0 ～ 255 の範囲で指定してください。");
        }
        
    } else if (command.startsWith("minGap ")) {
        int gap = command.substring(7).toInt();
        if (gap >= MIN_GAP_MS_MIN && gap <= MIN_GAP_MS_MAX) {
            minGapMs = gap;
            Serial.printf("最小間隔変更: %d ms\n", minGapMs);
        } else {
            Serial.printf("エラー: minGap は %d ～ %d の範囲で指定してください。\n",
                         MIN_GAP_MS_MIN, MIN_GAP_MS_MAX);
        }
        
    } else if (command.startsWith("file ")) {
        String fileCmd = command.substring(5);
        fileCmd.trim();
        
        if (fileCmd == "random" || fileCmd == "all") {
            currentSoundFile = -1;
            multiSoundMode = true;
            // すべての音源を有効化
            for (int i = 0; i < MAX_SOUND_FILES; i++) {
                soundFileFlags[i] = true;
            }
            Serial.println("音源モード: ランダム選択（全音源）");
            
        } else if (fileCmd.startsWith("mix ")) {
            // 複数音源指定 例: "file mix 0,2" で0番と2番を使用
            currentSoundFile = -1;
            multiSoundMode = true;
            
            // すべてを無効化
            for (int i = 0; i < MAX_SOUND_FILES; i++) {
                soundFileFlags[i] = false;
            }
            
            // 指定された音源を有効化
            String indices = fileCmd.substring(4);
            int start = 0;
            int commaPos;
            Serial.print("音源モード: 複数選択 (");
            
            do {
                commaPos = indices.indexOf(',', start);
                String indexStr = (commaPos == -1) ? indices.substring(start) : indices.substring(start, commaPos);
                indexStr.trim();
                
                int idx = indexStr.toInt();
                if (idx >= 0 && idx < MAX_SOUND_FILES) {
                    soundFileFlags[idx] = true;
                    Serial.printf("%s ", soundFiles[idx].c_str());
                }
                start = commaPos + 1;
            } while (commaPos != -1);
            
            Serial.println(")");
            
        } else {
            // 単一ファイル指定
            int fileIdx = fileCmd.toInt();
            if (fileIdx >= 0 && fileIdx < MAX_SOUND_FILES) {
                currentSoundFile = fileIdx;
                multiSoundMode = false;
                Serial.printf("音源モード: 固定選択 (%s)\n", soundFiles[currentSoundFile].c_str());
            } else {
                Serial.printf("エラー: file は 0～%d, 'random', 'mix 0,1,2' の形式で指定してください。\n", MAX_SOUND_FILES - 1);
            }
        }
        
    } else if (command == "list") {
        Serial.println("=== 使用可能コマンド ===");
        Serial.println("mode SOLO|CALL|CHORUS  - 発声モード変更");
        Serial.println("pitch <cents>          - ピッチ変更 (-500 ～ 500)");
        Serial.println("crowd <0-255>          - 群衆密度変更");
        Serial.println("minGap <ms>            - 最小発声間隔変更");
        Serial.println("file <0-2>             - 単一音源指定");
        Serial.println("file random            - 全音源ランダム選択");
        Serial.println("file mix <0,1,2>       - 複数音源指定 (例: mix 0,2)");
        Serial.println("status                 - 現在の状態表示");
        Serial.println("list                   - このヘルプ表示");
        
    } else if (command == "status") {
        printStatus();
        
    } else if (command.length() > 0) {
        Serial.printf("エラー: 不明なコマンド '%s'。'list' でヘルプを表示します。\n", command.c_str());
    }
}

// === 発声タイミング更新 ===
void updateVoiceTiming() {
    unsigned long now = millis();
    
    // 音声再生中はスキップ
    if (audioPlaying) return;
    
    // 最小間隔チェック
    if (now - lastVoiceTime < minGapMs) return;
    
    // 確率判定の時間になったかチェック
    if (now < nextVoiceCheck) return;
    
    // 発声確率計算
    float probability = calculateVoiceProbability();
    
    // 確率判定
    if (random(0, 10000) < probability * 10000) {
        triggerVoice();
        lastVoiceTime = now;
        // 次回チェックまでの時間をランダムに設定（50-200ms）
        nextVoiceCheck = now + random(50, 201);
    } else {
        // 確率で外れた場合も次回チェック時間を設定
        nextVoiceCheck = now + random(20, 101);
    }
}

// === 発声確率計算 ===
float calculateVoiceProbability() {
    float baseProbability = BASE_VOICE_PROBABILITY[currentMode];
    
    // 群衆密度による調整 (0-255 を 0.0-1.0 にスケール)
    float crowdFactor = crowd / 255.0f;
    
    // 個体の内向性による調整
    float shynessFactor = shyness;
    
    // 最終確率計算
    return baseProbability * crowdFactor * shynessFactor;
}

// === 発声トリガー ===
void triggerVoice() {
    Serial.println("🐸 ケロ鳴き！");
    
    // LED ADSR開始
    adsrState = ATTACK;
    adsrStartTime = millis();
    
    // 音声再生
    playRandomSound();
}

// === ランダム音源再生 ===
void playRandomSound() {
    int fileIndex;
    
    if (currentSoundFile >= 0) {
        // 固定ファイル指定
        fileIndex = currentSoundFile;
    } else {
        // ランダム選択（有効な音源から）
        int availableFiles[MAX_SOUND_FILES];
        int availableCount = 0;
        
        // 有効な音源をリストアップ
        for (int i = 0; i < MAX_SOUND_FILES; i++) {
            if (soundFileFlags[i]) {
                availableFiles[availableCount++] = i;
            }
        }
        
        if (availableCount == 0) {
            Serial.println("エラー: 有効な音源がありません");
            return;
        }
        
        // ランダム選択
        fileIndex = availableFiles[random(0, availableCount)];
    }
    
    String filename = "/sounds/" + soundFiles[fileIndex];
    playWAVFile(filename);
}

// === WAVファイル再生 ===
void playWAVFile(const String& filename) {
    if (!i2sInitialized) {
        Serial.println("エラー: I2S未初期化");
        return;
    }
    
    if (!SPIFFS.exists(filename)) {
        Serial.printf("エラー: ファイル未発見 %s\n", filename.c_str());
        return;
    }
    
    Serial.printf("再生開始: %s (ピッチ: %d cents)\n", filename.c_str(), pitchCents);
    
    File file = SPIFFS.open(filename);
    if (!file) {
        Serial.println("エラー: ファイルオープン失敗");
        return;
    }
    
    audioPlaying = true;
    
    // 簡易WAVヘッダスキップ（44バイト）
    file.seek(44);
    
    // ピッチ変更のためのサンプルレート調整
    float sampleRateMultiplier = centsToSampleRateMultiplier(pitchCents);
    uint32_t adjustedSampleRate = I2S_SAMPLE_RATE * sampleRateMultiplier;
    
    // I2Sサンプルレート変更
    i2s_set_sample_rates(I2S_NUM_0, adjustedSampleRate);
    
    // 音声データ再生
    const size_t bufferSize = 512;
    uint8_t buffer[bufferSize];
    uint8_t stereoBuffer[bufferSize * 2];  // ステレオ用バッファ
    size_t bytesWritten;
    
    while (file.available()) {
        size_t bytesRead = file.read(buffer, bufferSize);
        if (bytesRead > 0) {
            // 音量を最大に増幅（16-bit signed値として処理）
            int16_t* monoSamples = (int16_t*)buffer;
            int16_t* stereoSamples = (int16_t*)stereoBuffer;
            size_t sampleCount = bytesRead / 2;
            
            for (size_t i = 0; i < sampleCount; i++) {
                int32_t amplified = (int32_t)monoSamples[i] * 6;  // 6倍に増幅
                if (amplified > 32767) amplified = 32767;
                if (amplified < -32768) amplified = -32768;
                
                // モノラルからステレオに変換（両チャンネルに同じ値）
                stereoSamples[i * 2] = (int16_t)amplified;     // 左チャンネル
                stereoSamples[i * 2 + 1] = (int16_t)amplified; // 右チャンネル
            }
            
            i2s_write(I2S_NUM_0, stereoBuffer, bytesRead * 2, &bytesWritten, portMAX_DELAY);
        }
        
        // 他のタスクに時間を譲る
        yield();
    }
    
    // サンプルレートを元に戻す
    i2s_set_sample_rates(I2S_NUM_0, I2S_SAMPLE_RATE);
    
    file.close();
    audioPlaying = false;
    
    Serial.println("再生完了");
}

// === Centsからサンプルレート倍率への変換 ===
float centsToSampleRateMultiplier(int cents) {
    // 1セント = 1/1200オクターブ
    // 周波数比 = 2^(cents/1200)
    return pow(2.0, cents / 1200.0);
}

// === LED更新（ADSR） ===
void updateLED() {
    if (adsrState == IDLE) return;
    
    unsigned long elapsed = millis() - adsrStartTime;
    uint8_t brightness = 0;
    
    switch (adsrState) {
        case ATTACK:
            if (elapsed < ADSR_ATTACK_MS) {
                brightness = map(elapsed, 0, ADSR_ATTACK_MS, 0, 255);
            } else {
                adsrState = DECAY;
                adsrStartTime = millis();
            }
            break;
            
        case DECAY:
            if (elapsed < ADSR_DECAY_MS) {
                brightness = map(elapsed, 0, ADSR_DECAY_MS, 255, ADSR_SUSTAIN_LEVEL);
            } else {
                adsrState = SUSTAIN;
                adsrStartTime = millis();
            }
            break;
            
        case SUSTAIN:
            brightness = ADSR_SUSTAIN_LEVEL;
            if (elapsed > ADSR_SUSTAIN_MS) {
                adsrState = RELEASE;
                adsrStartTime = millis();
            }
            break;
            
        case RELEASE:
            if (elapsed < ADSR_RELEASE_MS) {
                brightness = map(elapsed, 0, ADSR_RELEASE_MS, ADSR_SUSTAIN_LEVEL, 0);
            } else {
                adsrState = IDLE;
                brightness = 0;
            }
            break;
    }
    
    currentBrightness = brightness;
    
    // 緑系の色でLED設定
    uint8_t green = brightness;
    uint8_t red = brightness / 4;  // 少し黄色味
    leds[0] = CRGB(red, green, 0);
    FastLED.show();
}

// === ステータス表示 ===
void printStatus() {
    Serial.println("\n=== 現在の状態 ===");
    
    String modeStr;
    switch (currentMode) {
        case SOLO: modeStr = "SOLO"; break;
        case CALL: modeStr = "CALL"; break;
        case CHORUS: modeStr = "CHORUS"; break;
    }
    
    Serial.printf("発声モード: %s (基本確率: %.2f)\n", 
                 modeStr.c_str(), BASE_VOICE_PROBABILITY[currentMode]);
    Serial.printf("ピッチ: %d cents\n", pitchCents);
    Serial.printf("群衆密度: %d (%.1f%%)\n", crowd, (crowd / 255.0f) * 100);
    Serial.printf("個体内向性: %.2f\n", shyness);
    Serial.printf("最小間隔: %d ms\n", minGapMs);
    
    // 音源モード表示
    if (currentSoundFile >= 0) {
        Serial.printf("音源モード: 固定 (%s)\n", soundFiles[currentSoundFile].c_str());
    } else {
        Serial.print("音源モード: ランダム選択 (");
        bool first = true;
        for (int i = 0; i < MAX_SOUND_FILES; i++) {
            if (soundFileFlags[i]) {
                if (!first) Serial.print(", ");
                Serial.print(soundFiles[i]);
                first = false;
            }
        }
        Serial.println(")");
    }
    
    Serial.printf("実効確率: %.4f (%.2f%%)\n", 
                 calculateVoiceProbability(), calculateVoiceProbability() * 100);
    Serial.printf("I2S状態: %s\n", i2sInitialized ? "初期化済み" : "未初期化");
    Serial.printf("LED状態: %s (明度: %d)\n", 
                 adsrState == IDLE ? "待機中" : "発光中", currentBrightness);
    Serial.println();
}

// === ESP-NOW受信コールバック（将来拡張用） ===
void onESPNowReceive(const uint8_t *mac, const uint8_t *data, int len) {
    if (len == sizeof(SyncFrame)) {
        SyncFrame* frame = (SyncFrame*)data;
        
        Serial.printf("ESP-NOW受信: beat=%llu, bpm=%.1f, mode=%d, crowd=%d\n",
                     frame->beat_ts_ms, frame->bpm_x10 / 10.0f, 
                     frame->mode, frame->crowd);
        
        // 将来的には受信データで同期制御を実装
        // 例: currentMode = (VoiceMode)frame->mode;
        //     crowd = frame->crowd;
    }
}