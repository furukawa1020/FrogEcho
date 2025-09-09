#ifndef CONFIG_H
#define CONFIG_H

// M5 Atom Echo ピン配置定義
// 公式資料に基づく設定（ESP32-PICO-D4）

// === I2Sオーディオピン ===
#define I2S_BCLK_PIN    19  // ビットクロック
#define I2S_LRCK_PIN    33  // L/Rクロック（ワードセレクト）
#define I2S_DOUT_PIN    22  // データアウト

// アンプ制御ピン（M5 Atom Echoの内蔵SPK AMP）
#define SPK_AMP_EN_PIN  21  // スピーカーアンプイネーブル

// === LEDピン ===
#define LED_PIN         27  // NeoPixel LED (WS2812)
#define LED_COUNT       1   // Atom Echoは1個のLED

// === ボタンピン ===
#define BUTTON_PIN      39  // 内蔵ボタン

// === I2S設定 ===
#define I2S_SAMPLE_RATE 22050
#define I2S_BITS_PER_SAMPLE 16
#define I2S_CHANNELS    1   // モノラル

// === サウンドファイル設定 ===
#define MAX_SOUND_FILES 3
#define SOUND_FILE_NAMES {"frog1.wav", "frog2.wav", "frog3.wav"}

// === 発声アルゴリズム設定 ===
#define MIN_GAP_MS_MIN  300
#define MIN_GAP_MS_MAX  1200
#define PITCH_CENTS_MIN -500
#define PITCH_CENTS_MAX 500

// === デバッグ設定 ===
#define DEBUG_SERIAL    1
#define SERIAL_BAUD     115200

// === ESP-NOW設定（将来拡張用） ===
#define ESPNOW_CHANNEL  1

// === その他の設定 ===
#define LED_BRIGHTNESS  50  // 0-255
#define SPIFFS_MOUNT_POINT "/spiffs"

// === 代替ピン設定（音が出ない場合の候補） ===
/*
 * 他のAtom Echoボードや個体差がある場合の代替ピン：
 * 
 * I2S_BCLK_PIN候補: 19, 26, 25
 * I2S_LRCK_PIN候補: 33, 25, 26  
 * I2S_DOUT_PIN候補: 22, 32, 23
 * SPK_AMP_EN_PIN候補: 21, 25, 26
 * 
 * 音が出ない場合は、上記の候補を試してください。
 * また、一部のボードではSPK_AMP_EN_PINが不要な場合があります。
 */

#endif // CONFIG_H
