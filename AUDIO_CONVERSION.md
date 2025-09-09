# 音源変換ガイド

## 必要な音源仕様
- **形式**: WAV (16-bit PCM)
- **サンプリングレート**: 22050Hz
- **チャンネル**: モノラル (1ch)
- **長さ**: 0.3～0.6秒程度
- **ファイル名**: frog1.wav, frog2.wav, frog3.wav

## 変換方法

### 方法1: FFmpegを使用（推奨）
1. FFmpegをインストール：
   ```
   winget install Gyan.FFmpeg
   ```
   または https://ffmpeg.org/download.html からダウンロード

2. convert_audio.bat を実行
   ```
   .\convert_audio.bat
   ```

### 方法2: オンライン変換ツール
1. https://convertio.co/mp3-wav/ にアクセス
2. kaeru_original.mp3 をアップロード
3. 設定を変更：
   - サンプリングレート: 22050Hz
   - チャンネル: モノラル
   - ビット深度: 16-bit
4. 変換後、ダウンロードして frog1.wav として保存

### 方法3: Audacity（無料ソフト）
1. Audacityをインストール: https://www.audacityteam.org/
2. kaeru_original.mp3 を開く
3. トラック→ミックス→モノラルにミックスダウン
4. トラック→リサンプル... → 22050Hz
5. ファイル→書き出し→音声の書き出し
   - 形式: WAV
   - サンプリングレート: 22050Hz
   - チャンネル: 1 (モノ)

### バリエーション作成
- frog1.wav: オリジナル
- frog2.wav: 少し高音（1.1倍速）
- frog3.wav: 少し低音（0.9倍速）

## ファイル配置
変換後、以下に配置：
```
data/sounds/
├── frog1.wav
├── frog2.wav
├── frog3.wav
└── kaeru_original.mp3 (元ファイル)
```
