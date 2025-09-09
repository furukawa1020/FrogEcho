@echo off
echo カエル音源変換スクリプト
echo.

REM FFmpegの確認
ffmpeg -version >nul 2>&1
if %errorlevel% neq 0 (
    echo FFmpegがインストールされていません。
    echo 以下のURLからダウンロードしてインストールしてください：
    echo https://ffmpeg.org/download.html#build-windows
    echo.
    echo または、Chocolateyを使用してインストール：
    echo choco install ffmpeg
    echo.
    echo またはwingetを使用してインストール：
    echo winget install Gyan.FFmpeg
    pause
    exit /b 1
)

echo FFmpegが見つかりました。音源を変換します...
echo.

REM 変換コマンド（MP3からWAVへ）
ffmpeg -i "data\sounds\kaeru_original.mp3" -ar 22050 -ac 1 -sample_fmt s16 -t 0.5 "data\sounds\frog1.wav"

REM バリエーション作成（ピッチを変えて）
ffmpeg -i "data\sounds\kaeru_original.mp3" -ar 22050 -ac 1 -sample_fmt s16 -af "asetrate=22050*1.1,aresample=22050" -t 0.4 "data\sounds\frog2.wav"
ffmpeg -i "data\sounds\kaeru_original.mp3" -ar 22050 -ac 1 -sample_fmt s16 -af "asetrate=22050*0.9,aresample=22050" -t 0.6 "data\sounds\frog3.wav"

echo.
echo 変換完了！以下のファイルが作成されました：
echo - data\sounds\frog1.wav (オリジナル)
echo - data\sounds\frog2.wav (高音バージョン)
echo - data\sounds\frog3.wav (低音バージョン)
echo.
pause
