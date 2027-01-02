# Máy chủ giọng nói Bin Desk AI (v2.0)

Máy chủ nhẹ viết bằng Python giúp Bin Desk nghe tiếng Việt, trò chuyện với tính cách tùy biến (ngoan hiền, lầy lội, trợ lý gọn, động viên hoặc vai trò bạn tự viết), điều khiển tiện ích trên Bin và phát giọng nói tiếng Việt qua loa ES8311.

## Cài đặt nhanh (3 bước)

1. **Cài Python 3.10+ và gói giọng đọc tiếng Việt miễn phí:**
   ```sh
   pip install -r server/requirements.txt
   ```
   *(Nếu đã có `ffmpeg` trên máy, chỉ cần `pip install edge-tts`. Không cần `av`.)*

2. **Lấy khóa Gemini API miễn phí** tại [Google AI Studio](https://aistudio.google.com/apikey) rồi chạy máy chủ:
   - **Windows PowerShell:**
     ```powershell
     $env:GEMINI_API_KEY="AIza..."
     $env:BIN_SERVER_TOKEN="mat-khau-tuy-chon"
     py server/bin_server.py
     ```
   - **Linux / macOS:**
     ```sh
     export GEMINI_API_KEY="AIza..."
     export BIN_SERVER_TOKEN="mat-khau-tuy-chon"
     python3 server/bin_server.py
     ```
   Mở `http://<IP-máy-tính>:8787/health` trên trình duyệt, thấy `{"ok": true, ...}` là xong.

3. **Kết nối trên Bin Desk:**
   - Mở trang quản lý của Bin (**Cài đặt → Wi-Fi** → quét QR, nhập PIN).
   - Ở mục **Trợ lý AI & Tính cách**:
     - Nhập **Địa chỉ máy chủ AI**: `http://<IP-máy-tính>:8787` (cùng mạng Wi-Fi với Bin, hoặc `https://...` nếu chạy trên VPS).
     - Nhập **Mã truy cập** (nếu đã đặt `BIN_SERVER_TOKEN`).
     - Chọn **Vai trò / Tính cách** (`Ngoan hiền`, `Lầy lội`, `Trợ lý gọn`, `Động viên`, hoặc `Tùy chỉnh`) và gõ mô tả tính cách bạn thích.
     - Chọn **Giọng đọc** (`Nữ Hoài My` / `Nam Nam Minh`) rồi bấm **Lưu trợ lý AI**.
   - Quay về Trang chính trên Bin, chạm nút **Nói** phía trên để bắt đầu trò chuyện!

## Biến môi trường tùy chọn

| Biến | Mặc định | Ý nghĩa |
|---|---|---|
| `BIN_AI_PROVIDER` | `gemini` | `gemini` hoặc `openai` |
| `GEMINI_API_KEY` | *(bắt buộc nếu dùng Gemini)* | Khóa Google AI Studio |
| `GEMINI_MODEL` | `gemini-2.5-flash` | Model Gemini hỗ trợ nghe trực tiếp audio |
| `OPENAI_API_KEY` | *(nếu dùng OpenAI)* | Khóa OpenAI (dùng Whisper + GPT-4o-mini) |
| `BIN_TTS` | `edge` | `edge` (miễn phí, giọng Việt tự nhiên), `openai` (không cần ffmpeg) hoặc `none` (chỉ hiện chữ) |
| `BIN_SERVER_TOKEN` | *(trống)* | Mã Bearer bảo vệ máy chủ |
| `BIN_PORT` | `8787` | Cổng HTTP |

## Ví dụ câu lệnh điều khiển tiện ích bằng giọng nói
- *"Đặt hẹn giờ 5 phút"* / *"Hủy hẹn giờ"*
- *"Bắt đầu Pomodoro"* / *"Tạm dừng Pomodoro"*
- *"Đặt báo thức 6 giờ 30 sáng"* / *"Tắt báo thức"*
- *"Giảm độ sáng xuống 30 phần trăm"* / *"Tăng âm lượng lên 90%"*
- *"Đổi giao diện sang màu biển sâu"* / *"Chuyển sang đồng hồ lớn"*
- *"Bật chế độ ban đêm"* / *"Nhắc uống nước mỗi 45 phút"*
- *"Cập nhật thời tiết giúp mình"*
