# 中央氣象署真實資料轉接（選用）

從官方 [F-C0032-001 今明 36 小時預報](https://opendata.cwa.gov.tw/dataset/forecast/F-C0032-001) 讀取指定縣市，選出目前有效的預報時段，顯示最低／最高預報溫度與降雨機率。**是預報區間，不是你所在位置的實測氣溫。** 顯示欄位的時間是預報有效區間；observed_at 是轉接程式取得資料的時間。

在教師電腦上自行取得氣象署授權碼，不發給同學。不需額外 Python 套件。從本目錄以 PowerShell 執行：

```powershell
$env:CWA_API_KEY = '在這裡填入自己的氣象署授權碼'
python .\cwa_weather.py --city 臺北市 --out cwa-live.json
```

預設每 15 分鐘查一次，失敗不覆蓋最後成功資料。讓第 04 章的 teacher bridge 以 `--live-file` 指向這個檔案的完整路徑；如果要只顯示此來源，再加 `--no-sample`。橋接參數和 Broker 請看上一層 README。其他卡片若未接實際供應來源，不顯示成即時資料。

無金鑰的格式練習（輸出標為 sample，和真實資料不同）：

```powershell
python .\cwa_weather.py --fixture cwa_fixture.json --at 2026-12-17T19:00:00+08:00 --out cwa-live.json
```

此包已測試用範本資料產出正確欄位，未使用教師的真實金鑰，也沒有驗證現場外網。
