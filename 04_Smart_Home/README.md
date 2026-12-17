# 第 12 堂｜04 自製智慧家庭面板
**學生版：每組燒錄 CYD，控一盞低壓燈、查看一張相機照片、讀一張 Open Data 卡。** 老師可另展示家電，但不用 Home Assistant，不要求學生動市電。

## 使用的電腦、板子和網路
- 教師電腦：Python 3.10 或更新版本、本機 Mosquitto MQTT Broker，一人啟動，全班共用。
- 面板：傳統 ESP32-2432S028R、ILI9341、電阻式 XPT2046 觸控（並非所有 CYD 同腳位或同驅動。有原本可用的顯示設定就先保留）。
- 每組低壓燈：另一塊一般 ESP32 開發板、LED、330 Ω 電阻。GPIO25 經電阻至 LED 正極，負極至 GND。若板型不是一般 ESP32 Dev Module，先確認可用腳位，勿直接照抄。不要插到 CYD 或 ESP32-CAM 的 GPIO25。
- 共用相機：Freenove ESP32-WROVER-CAM，或使用舊 CameraWebServer 的 QVGA JPEG 端點；相機不必每組各一個。
- 以上設備及電腦連同一個可互通的區網。教室 Wi-Fi 若隔離用戶，請改用教師準備的獨立教學基地台。不要將家電控制、MQTT 或相機端點暴露至外網。範例 MQTT 明文，只適合隔離的教學網段。

## 1｜老師電腦：先啟動 MQTT，再啟動資料
1. 用 `ipconfig` 找連到教學區網的 IPv4，例如 `192.168.1.50`。將 `PC/mosquitto-classroom.conf` 中 listener 後面的範例 IP 改為此 IP。
2. 安裝 Mosquitto，開終端機進入 `04_Smart_Home/PC`，執行：
   ```powershell
   mosquitto -c mosquitto-classroom.conf -v
   ```
   Windows 防火牆僅允許教學所用的私人區網。不要把 `allow_anonymous true` 用在不受控網路；正式部署須設帳密、主題權限和安全傳輸。若已有區網 Broker，可直接用其 IP、埠號和帳密，不再另開同一埠。
3. 另開終端機，預設播送明確標示的樣本資料。先讓板子有東西可看，再接實際來源：
   ```powershell
   python teacher_bridge.py --host 192.168.1.50
   ```
   若要啟用電腦模擬燈與相機：
   ```powershell
   python teacher_bridge.py --host 192.168.1.50 --simulate-group demo --snapshot-host 192.168.1.50 --snapshot-http-port 8083
   ```
   面板此時用 `GROUP_ID="demo"`、`CAMERA_URL="http://192.168.1.50:8083/capture"`。照片本身印有 SAMPLE，不是實景。不要讓實板和模擬程式同用一個組號。如已有認證，Python 用環境變數 `MQTT_USER`、`MQTT_PASSWORD`。
4. 環境資料可由電腦統一查詢，再由轉接程式發布；看第 02 章的即時 API 操作。若即時程式直接發布 `mc12/open/weather`，關掉這支的對應資料發布，避免兩個來源互蓋（可用 `--no-data`）。若即時抓取程式改為寫入本地檔案，可使用下列介面：
   ```powershell
   python teacher_bridge.py --host 192.168.1.50 --live-file feeds.json --no-sample
   ```
   ```json
   {"weather":{"label":"New Taipei","value":"26 C / rain 30%","source":"CWA","observed_at":"2026-12-17T19:00:00+08:00","max_age_s":3600}}
   ```
   本例的時間和數字只用來說明欄位。取樣資料的時間請填**採集／發布時間**，不要用「我剛剛重新送出」的時間；API 失敗仍可顯示舊值，但須標示過期。可填 `bus`、`weather`、`air`，欄位同上；內建小字型先用英文 ASCII。

## 2｜硬體測試
1. **低壓燈**：用 Arduino IDE 開 `ESP32_LowVoltage_LED/ESP32_LowVoltage_LED.ino`。Boards Manager 用 Espressif Arduino-ESP32 3.3.12，板型 ESP32 Dev Module；Library Manager 安裝 ArduinoJson 7.x。填 `config.h` 的 Wi-Fi、Broker IP、埠號與組號（g01、g02…）。燒錄並開 115200 序列監控視窗。未連網時仍可重試；出廠程式開機先關燈。
2. **實體相機**：Freenove WROVER 使用 `ESP32_CAM_Snapshot/ESP32_CAM_Snapshot.ino`，選 ESP32 Wrover Module，確定相機排線、PSRAM 和板型。填 Wi-Fi 資料；燒錄後從 115200 監控視窗讀 IP。先從同區網電腦進 `http://相機IP/capture`，能看到照片才能填進面板。這支只支援 Freenove WROVER 接腳，勿套 AI Thinker 或 ESP32-S3；不提供直播。
3. **CYD 面板**：Library Manager 安裝 TFT_eSPI、XPT2046_Touchscreen、ArduinoJson 7.x。選 ESP32 Dev Module。已有可顯示的相同 CYD 設定可以沿用；需要設定時，先備份 `TFT_eSPI/User_Setup.h`，再用 `Arduino_Setup/User_Setup_CYD_Lesson12.h` 內容取代它。保留 TFT 使用預設 VSPI，不要開 `USE_HSPI_PORT`，觸控已由程式使用另一條 SPI。空白、反應錯位或版本不同，先核對驅動、背光和觸控設定，不要一直重燒其他裝置。
4. 開 `CYD_Panel/CYD_Panel.ino`，修改 `config.h` 的 Wi-Fi、Broker、與 LED 板相同的組號、相機網址。觸控方向不對時可打開 `PRINT_TOUCH_RAW` 抄四角，調整 SWAP、FLIP 或 min/max。不要把 Wi-Fi 密碼寫回發給同學的範本。
5. 面板排錯順序：Wi-Fi → MQTT → 組號一致 → LED 實際亮／滅 → 看匹配回報 → 手機瀏覽器先看相機 endpoint → 再開 CYD 的相機頁。

## 3｜驗收
- 按開／關：先顯示等裝置，再顯示帶本次 ID 的回報。板子只回報 GPIO 控制狀態，不是獨立的亮度量測。
- 點 Camera：這個按鈕透過區網 HTTP 拍取單張 JPEG；圖太大、格式不對或逾時會顯示失敗。教學相機使用 QVGA 320×240，面板縮小顯示。教師可以拍同一張桌子，開燈後再拍看桌面是否變亮。
- 點 Open Data：看三張卡片的名稱、資料與時間。SAMPLE 是示例，LIVE 是合乎新鮮條件的真實來源，STALE／UNKNOWN 不作當下依據。
- 拔掉 LED 裝置或相機一端：面板不能把上一筆燈狀態或舊照片當現在。可再拔外網、保留區網，確認本地控制仍運作，外部資料到期後會標示過期。本地 MQTT 斷線時，送不出去就不排隊。
- **小討論：** 人坐到桌前（觸發）＋桌面太暗（條件）→ 開燈（動作）。已手動關閉時，在同一次使用期間不要自動打開。本節先比較監看／手動控制／自動化，沒有把自動開燈寫死到學生範例。

## 不同資料走不同路
`CYD → MQTT mc12/<組號>/light/set → ESP32 → /state → CYD`。指令 JSON `{"id":"abc","power":true}`，不使用 retained；狀態每 3 秒回報，不靠舊 retained 值畫燈況。按鈕發出後 5 秒收不到同 ID 回報即標示未確認。電腦統一發 `mc12/open/{bus,weather,air}`，資料過期或 25 秒沒收到新廣播都不標成即時。照片由 CYD 單獨走 HTTP，不透過 Broker。

## 教師選配｜單一繼電器
`Teacher_Local_Relay` 是獨立的 Arduino 觸控範例，不上 MQTT、不接相機、不需要 Home Assistant。預設 `RELAY_PIN=-1` 禁止輸出；教師先照真實板型和驅動模組確認**可用腳位、輸入電壓、有效高低與上電安全狀態**，再在 `config.h` 啟用。這份程式只示範 **CYD 的低壓控制端**，不提供市電接線；GPIO 不可直接驅動繼電器線圈。課堂學生只使用上述低壓 LED。若教師要展示市售插座帶家電，使用已完整封裝、適用當地與負載額定的插座產品及其支援的控制介面，不開拆或改裝市電側。插座種類和通訊未確認前，不能假定它能用相同 GPIO 程式控。

## 教師選配｜RM4 mini 紅外線（實機未驗）
`PC/learn_ir.py` 和 `teacher_bridge.py` 的選配模式，**用電腦轉接而非 Home Assistant**。僅在你自己的 RM4 mini 與確認是紅外線遙控的風扇上操作。先在原廠 App 完成入網與允許本地控制（若該韌體提供設定），並確認能控制家電。若遙控只提供一個「電源切換」鍵，不當成獨立開／關來用，此範例就不啟用。
```powershell
python -m pip install broadlink
python learn_ir.py 192.168.1.70 fan_on.hex
python learn_ir.py 192.168.1.70 fan_off.hex
python teacher_bridge.py --host 192.168.1.50 --ir-host 192.168.1.70 --ir-group teacher --ir-on-file fan_on.hex --ir-off-file fan_off.hex
```
在教師 CYD 設 `GROUP_ID="teacher"`、`ENABLE_FAN=true`。兩個不同的已學封包須人工驗證確實代表獨立開／關，而不是同鍵的兩次擷取。面板即使看到「IR sent」，也只表示已送出紅外線指令，不代表電扇已運轉或停止。這段不排入學生必做，不會自行追蹤或重複發送。

## 選用：真實天氣預報
見 [CWA_Adapter/README.md](CWA_Adapter/README.md)。氣象署授權碼只留在教師電腦。實際 API 帳密和課堂網路未測；預設示例資料不需要金鑰。

## 自測
在 `PC` 執行 `python -m unittest -v test_bridge`；測試 MQTT 對答用本機測試端，不控制實板。教室使用前仍應試燒相同硬體，並實測 Wi-Fi、觸控和顏色。
參考：[Freenove WROVER 相機腳位](https://docs.freenove.com/projects/fnk0060/en/latest/fnk0060/codes/C/Preface.html#cam-pin)；[MQTT／Mosquitto](https://mosquitto.org/documentation/)；[python-broadlink](https://github.com/mjg59/python-broadlink)。

