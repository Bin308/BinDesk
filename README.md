# Bin Desk v2.1.0

Bin là trợ lý để bàn tiếng Việt cho **LCDWIKI ES3C40P** (ESP32-S3 N16R8, màn hình ngang 4 inch ST7796S, cảm ứng FT6336U, codec ES8311). Bạn có thể chọn Gemini trực tiếp hoặc [máy chủ riêng](server/bin_server.py), chỉnh tính cách, giọng nói và điều khiển các tiện ích trên bàn. Xem [lộ trình](ROADMAP.md).

## Trò chuyện nhiều lượt

1. Từ màn hình chính, chạm **Nói** một lần. Khi thấy **Micro bật**, nói một câu ngắn. Bin đợi khoảng 0,7 giây sau khi bạn ngừng nói rồi tự gửi. Bạn cũng có thể chạm **Gửi ngay** khi Bin đã nhận giọng. Mỗi đoạn ghi dài tối đa 8 giây, tính cả phần đệm đầu câu.
2. Khi **Micro tắt**, Bin đang xử lý hoặc trả lời. Chạm **Dừng nói** nếu muốn bỏ qua phần đọc. Sau khi loa dừng, Bin chờ khoảng 350 ms trước khi mở lại micro. Đợi dòng **Mời nói** rồi hỏi tiếp.
3. Chạm **Kết thúc** hoặc **Về** để đóng phiên. Bạn cũng có thể nói riêng câu “Dừng trò chuyện” hoặc “Tạm biệt Bin” khi micro bật. Lệnh nói phụ thuộc vào kết quả nhận dạng trên máy chủ. Sau 30 giây không phát hiện giọng, Bin về màn hình chính và bỏ đoạn chờ. Báo thức, hẹn giờ và Pomodoro đến hạn cũng kết thúc cuộc trò chuyện.

**Quyền riêng tư và chi phí.** Trong một phiên, âm thanh phát hiện được sẽ gửi tới dịch vụ AI đã chọn. Tiếng người khác hay tiếng TV có thể làm Bin gửi ngoài ý muốn. Khi gọi Gemini trực tiếp, Bin gửi kèm tối đa bốn cặp câu hỏi và trả lời gần nhất dưới dạng chữ. Bin xóa lịch sử phiên trong RAM khi thoát. Máy chủ riêng vẫn dùng giao thức BINV1 cũ và tự quản lý ngữ cảnh nếu có. Mỗi lượt có thể tính vào hạn mức API. Không đưa khóa cá nhân vào mã nguồn.

**Thử trên bo.** Nói “Tôi định đi Huế”, rồi hỏi “Ở đó có gì hay?” mà không chạm màn hình lần nữa. Thử để im 30 giây, sau đó mở phiên mới. Thử thêm ở âm lượng thường dùng và khi có hẹn giờ. Nếu cần đo độ trễ, nhật ký nối tiếp có thời lượng WAV, thời gian Gemini trả văn bản và thời gian tạo giọng từ văn bản (TTS). Hai yêu cầu mạng này vẫn tách biệt trong v2.1.0.

![Màn hình mẫu vẽ từ mã firmware với giờ minh họa](BinDesk.png)

## Dò Wi-Fi trong v1.3.2

1. Mở **Cài đặt → Wi-Fi**. Nếu Bin đang dùng mạng nhà, chọn **Đổi Wi-Fi**. Bin dò các mạng 2,4 GHz trong vài giây trước khi mở điểm phát. Bên cạnh thời gian còn lại, màn hình báo số mạng tìm thấy hoặc lỗi dò.
2. Kết nối điện thoại với Wi-Fi của Bin. Mở lại [trang thiết lập](http://192.168.4.1) và nhập PIN. Danh sách mạng có thể hiển thị ngay cả khi chưa tải được các cài đặt khác. Bin chỉ giữ kết quả tạm trong phiên này và dùng lại tối đa 90 giây.
3. Chọn tên mạng hoặc bấm **Dò lại** để làm mới. Bin thử thêm một lượt nếu lượt đầu thất bại hoặc không có tên mạng. Với mạng ẩn, nhập tên thủ công. Danh sách chỉ mở trên điểm phát của Bin sau khi kiểm tra PIN.

## Thay đổi trong v1.3.1

- Báo thức được ưu tiên khi trùng hẹn giờ hoặc Pomodoro. Đóng một chuông vẫn giữ các chuông còn chờ và lịch báo lại. Có thể chỉnh từng phút trên Bin.
- Hẹn giờ, Pomodoro và báo lại tính theo thời gian thực đã trôi qua. Màn hình chính và các trang tiện ích dùng chung lịch ban đêm.
- Trang quản lý cần PIN mới đọc được cài đặt. Khi tải lỗi, chạm **Tải lại cài đặt**. Bin chỉ lưu các trường đã sửa và xác nhận sau khi ghi bộ nhớ thành công. **Thử loa** dùng âm lượng đang chọn, sau đó khôi phục mức cũ.
- Khi đổi địa điểm, Bin bỏ kết quả thời tiết của nơi cũ. Tọa độ bằng 0 được giữ nguyên. Đã sửa hai trường hợp ngày âm bằng 0.
- **Để sau** khi thiết lập Wi-Fi lần đầu sau OTA không còn gây quay lui nhầm. Trang quản lý thông báo bình thường khi Bin đã ở phiên bản mới nhất.

Nếu đang mở trang quản lý của bản cũ, hãy tải lại trang sau khi nâng cấp. Báo thức chờ và bộ đếm nằm trong RAM. Tránh khởi động lại hoặc cài firmware khi đang đếm giờ.

## Nạp lần đầu

1. Kiểm tra tem **ES3C40P** và [sao lưu chương trình gốc](HUONG_DAN.md) trước khi ghi. Nạp USB sẽ thay thế cả chương trình, bảng phân vùng và dữ liệu cấu hình ở vùng đầu flash.
2. Trong [Releases](https://github.com/Bin308/BinDesk/releases), tải bản cho bo này có đuôi **_USB.bin**. Nếu đang dùng gói đã nhận trong chat, chọn tệp tương ứng.
3. Dùng Chrome hoặc Edge trên máy tính mở [ESP Tool của Espressif](https://espressif.github.io/esptool-js/), cắm cáp USB-C dữ liệu, chọn **Connect** và đúng cổng ESP32-S3. Địa chỉ **0x0**, bỏ chọn **Erase all**, chọn tệp USB rồi nhấn **Program**. Chờ báo thành công, sau đó nhấn RESET.
4. Quét mã Wi-Fi trên Bin hoặc kết nối thủ công với mạng Bin-XXXX. Mở http://192.168.4.1 và nhập mã PIN trên màn hình. Điền mạng nhà 2,4 GHz. Khi kết nối thành công, Bin đồng bộ giờ Việt Nam.
5. Nếu màn hình ngược, nhấn nhanh BOOT sau khi máy đã chạy. Giữ BOOT khoảng 3 giây để căn bốn góc cảm ứng. Xem [hướng dẫn kiểm tra và cập nhật](HUONG_DAN.md).

## Nâng cấp không dây

- **Cập nhật trực tiếp từ GitHub (từ v1.1.1):** Khi đã ghép khóa ký cố định (`BIN_SIGNING_PEM`) và kho ở chế độ Public, Bin tự kiểm tra bản mới trên GitHub Releases khi có Wi-Fi. Khi có bản mới, màn hình chính và ô **Cập nhật** trong **Cài đặt** sẽ báo phiên bản mới; chạm **Cập nhật** để Bin tự tải qua HTTPS, kiểm tra chữ ký rồi chờ bạn chạm xác nhận trên màn hình.
- **Cập nhật cục bộ qua điện thoại (hoặc ghép khóa lần đầu):** Vuốt sang trang **Cài đặt** → chạm **Wi-Fi**, mở địa chỉ Bin hiển thị bằng điện thoại cùng mạng. Nhập PIN và chọn gói **_OTA.bin**. Kiểm tra mã trên màn hình với **CONFIRM.txt** từ bản phát hành đáng tin cậy rồi chạm xác nhận. Giữ nguồn ổn định. Tệp USB gộp và gói OTA không thể dùng thay nhau.

## Phát triển

- [firmware/BinDesk](firmware/BinDesk) chứa sketch Arduino, trình điều khiển, giao diện, máy chủ trên thiết bị và bảng phân vùng. [Face.h](firmware/BinDesk/Face.h) là bộ điều khiển biểu cảm, không phụ thuộc Arduino nên kiểm thử được trên máy tính.
- [tools/build.py](tools/build.py) kiểm tra logic giao diện, biên dịch, tạo hai tệp và kiểm tra chữ ký. [Hướng dẫn biên dịch](DEVELOPMENT.md) có quy trình phát hành và cấu hình tùy chọn.
- Phông Nunito Bold theo [SIL OFL](Nunito-OFL.txt). Thông số chân từ [LCDWIKI](https://www.lcdwiki.com/4.0inch_ESP32-S3_Display) và [sơ đồ ES3C40P](https://www.lcdwiki.com/res/ES3C40P/4.0inch_ESP32-S3_Display_Schematic.pdf).
- Đã biên dịch cho ESP32-S3 và kiểm tra trên máy tính. Cần thử trên bo thật để xác nhận hướng hiển thị, cảm ứng, âm thanh, kết nối và rollback.
