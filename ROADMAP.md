# Lộ trình Bin Desk AI

Mỗi giai đoạn là một bản firmware chạy độc lập, thử trên bo thật xong mới làm tiếp. Ưu tiên hoàn thiện v1.0 đến v1.3: dù chưa có AI, Bin vẫn là thiết bị hữu ích và dễ thương để dùng hằng ngày.

| Phiên bản | Mục tiêu | Trạng thái |
|---|---|---|
| v1.0 | Hoạt động ổn định trên phần cứng | Xong phần mềm (1.0.2), cần thử trên bo |
| v1.1 | Bin có khuôn mặt và biểu cảm | Đã hoàn thành (1.1.3) |
| v1.2 | Đồng hồ thông minh để bàn | Đã hoàn thành (1.2.0) |
| v1.3 | Quản lý và cập nhật từ xa | Đã hoàn thành (1.3.2) |
| v2.0 | Trợ lý giọng nói AI & tùy biến tính cách | Đã hoàn thành (2.0.5) |
| v2.1 | Trò chuyện nhiều lượt, nhớ trong phiên | Đã hoàn thành (2.1.2) |
| v2.2 | Gemini Live thời gian thực (WebSocket PCM) | Đã hoàn thành (2.2.3) |
| v2.3 | Trí nhớ dài hạn, chào theo giờ, biểu cảm ngữ cảnh & riêng tư micro | Đã hoàn thành (2.3.0) |
| v2.4 | Xiaozhi Cloud (WebSocket + Opus + mã kích hoạt + MCP) | Đã có v2.4.0 |
| v3.0 | Trợ lý máy tính | Chưa làm |
| v3.1 | Trợ lý máy in 3D | Chưa làm |
| v4.0 | Hệ sinh thái hoàn chỉnh | Chưa làm |

## v1.0: Nền tảng firmware
- [x] Màn hình và cảm ứng ngang 480 × 320, xoay 180°, căn 4 góc
- [x] Kiểm tra màn hình, micro, loa, bộ nhớ
- [x] Wi-Fi (QR, PIN, dò mạng), đồng bộ giờ Việt Nam
- [x] Lưu cấu hình trong NVS
- [x] Màn hình khởi động Bin (từ v1.1 có thêm hoạt ảnh mở mắt)

## v1.1: Giao diện và biểu cảm
- [x] Giao diện chính mới: khuôn mặt, đồng hồ, gợi ý vuốt, chấm báo trang
- [x] Bộ điều khiển biểu cảm `Face.h`: chớp mắt (có lúc chớp đôi), đảo mắt, thở nhẹ
- [x] Biểu cảm: bình thường, cười, buồn, ngạc nhiên, trái tim, ngáp, buồn ngủ, ngủ (có chữ z bay lên)
- [x] Phản ứng chạm: chạm thì cười và nhìn theo ngón tay, giữ thì hiện trái tim, chạm nhanh 4 lần thì ngạc nhiên, chạm khi đang ngủ thì giật mình
- [x] Trang khuôn mặt toàn màn hình
- [x] Vuốt ngang chuyển trang: Khuôn mặt ← Trang chính → Cài đặt
- [x] Tự buồn ngủ, ngủ và giảm đèn nền khi không dùng, ngủ sớm hơn vào ban đêm
- [x] Chỉ gửi vùng khuôn mặt khi có hoạt ảnh (vẽ lại từng phần), lưu sẵn nền trong PSRAM
- [ ] Thử trên bo: độ mượt, thời gian phản hồi khi chạm, ngưỡng vuốt

## v1.2: Tiện ích để bàn
- [x] Lịch âm dương Việt Nam (`Lunar.h`, múi giờ UTC+7, có Can Chi và tháng nhuận)
- [x] Thời tiết (`Weather.h`, Open-Meteo miễn phí, chọn thành phố/tọa độ qua điện thoại)
- [x] Báo thức (hằng ngày + báo lại 5 phút) và Hẹn giờ đếm ngược có chuông loa ES8311
- [x] Pomodoro (25p tập trung / 5p nghỉ ngắn / 15p nghỉ dài sau 4 phiên)
- [x] Nhắc uống nước và nghỉ mắt (tự tắt trong giờ nghỉ đêm và khi đang chạy Pomodoro tập trung)
- [x] Chế độ ban đêm (tùy chỉnh khung giờ, độ sáng đêm, tự tắt tấm nền sau 15 phút)
- [ ] Thử trên bo: độ chính xác thời tiết, âm lượng chuông báo thức/nhắc nhở

## v1.3: Quản lý thiết bị
- [x] Trang quản lý trên điện thoại hoặc máy tính (PIN, 10 phút, hiển thị trạng thái phân vùng/PSRAM)
- [x] Cấu hình Wi-Fi, thời tiết, báo thức, lịch nhắc và chế độ ban đêm từ trang quản lý
- [x] Điều chỉnh âm lượng loa (0–100%, nút thử loa) và độ sáng màn hình từ web và trên Bin
- [x] Đổi bảng màu (5 theme: Đêm tím, Biển sâu, Rừng thông, Hoàng hôn, Tối giản) và 3 bố cục trang chính (`Cân bằng`, `Đồng hồ lớn`, `Tối giản`)
- [x] OTA cục bộ và OTA trực tiếp từ GitHub có ký số ECDSA P-256, tự quay về bản trước nếu khởi động lỗi
- [ ] Thử trên bo: thanh trượt âm lượng/độ sáng, 5 bảng màu và 3 bố cục trang chính

## v2.0: Trợ lý giọng nói
- [x] Chạm nút **Nói** trên màn hình chính để bắt đầu trò chuyện (`Page::Voice`, tự dừng khi ngừng nói nhờ VAD)
- [x] Nhận diện giọng nói tiếng Việt và kết nối AI qua máy chủ nhẹ [server/bin_server.py](server/bin_server.py) (hỗ trợ Gemini 2.5 Flash và OpenAI)
- [x] Tùy biến vai trò & tính cách: 4 tính cách có sẵn (*Ngoan hiền*, *Lầy lội*, *Trợ lý gọn*, *Động viên*) + ô mô tả tính cách tự do + chọn giọng nữ/nam
- [x] Chuyển văn bản thành giọng nói tiếng Việt (Edge-TTS miễn phí hoặc OpenAI TTS) phát trực tiếp ra loa ES8311 kèm nhép miệng theo âm thanh
- [x] Biểu cảm riêng khi nghe (`Listening`), suy nghĩ (`Thinking`) và trả lời (`Speaking` + biểu cảm AI chọn)
- [x] Điều khiển tiện ích trên Bin bằng giọng nói (hẹn giờ, Pomodoro, báo thức, độ sáng, âm lượng, bảng màu, bố cục, chế độ đêm, nhắc uống nước/nghỉ mắt, thời tiết)
- [ ] Thử trên bo thật: ngưỡng VAD micro ES8311, độ mượt streaming PCM loa và tốc độ phản hồi máy chủ AI

## v2.1 – Trò chuyện nhiều lượt

- [x] Một lần chạm để bắt đầu, nghe lại sau khi phát xong, hết phiên khi im lặng 30 giây.
- [x] Gemini trực tiếp nhận tối đa bốn lượt trước trong cùng phiên. Không ghi lịch sử vào flash.
- [x] Kết thúc phiên khi có báo thức, hẹn giờ, Pomodoro hoặc mất Wi-Fi.
- [ ] Đo độ trễ và thử thu giọng, tiếng vọng từ loa sau, tiếng ồn và khả năng hỏi tiếp trên thiết bị thật.

### Dự kiến sau khi thử v2.1

- **v2.2** — Thử tích hợp Xiaozhi với kích hoạt tài khoản, âm thanh Opus qua WebSocket. Kiểm tra khả năng sử dụng dịch vụ với bo và tài khoản trước khi quyết định chuyển.
- **v2.3** — Thử đánh thức bằng giọng nói, đánh giá khả năng nhận cụm “Bin ơi”.
- **v2.4** — Thử khử tiếng vọng và ngắt lời khi loa đang phát.
- **v2.5** — Xem xét MCP cho các tiện ích điều khiển thiết bị.

Các ý tưởng nhớ dài hạn theo lựa chọn của người dùng, quản lý và xóa ký ức, chào theo giờ sẽ được đánh giá riêng.

## v3.0: Trợ lý máy tính
CPU, GPU, RAM, nhiệt độ; âm lượng, nhạc, thông báo; phần mềm đi kèm trên Windows.

## v3.1: Trợ lý máy in 3D
Kết nối Bambu Lab nếu model và giao thức hỗ trợ; tiến độ, thời gian còn lại, nhiệt độ bàn và đầu phun, báo lỗi, đọc thông báo khi in xong.

## v4.0: Hệ sinh thái
Home Assistant, nhà thông minh, nhiều nhà cung cấp AI, kết hợp AI nội bộ và đám mây, kho giao diện và biểu cảm, tối ưu hiệu năng và độ ổn định.
