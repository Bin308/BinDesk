# Bin Desk v1.0.0 · Hướng dẫn nạp lần đầu

## 1. Giữ bản cũ để có thể quay lại

Chỉ sử dụng với **LCDWIKI ES3C40P N16R8**. Cần cáp USB-C truyền dữ liệu. Bản USB ghi đè trình khởi động, bảng phân vùng, cài đặt và ứng dụng trong vùng được ghi. Bỏ chọn Erase all vẫn mất dữ liệu ở vùng đó. Hãy sao lưu trước nếu muốn phục hồi.

Trên Windows cài [Python 3.10 trở lên](https://www.python.org/downloads/windows/). Vào Device Manager → Ports (COM & LPT) để xem cổng xuất hiện khi cắm bo. Mở PowerShell trong thư mục muốn lưu. Thay COM5 bằng cổng thật và đóng các phần mềm khác đang dùng cổng này.

```powershell
py -m pip install "esptool>=5,<6"
py -m esptool --chip esp32s3 --port COM5 -b 460800 read-flash 0 ALL ban-goc-ES3C40P.bin
(Get-Item .\ban-goc-ES3C40P.bin).Length
```

Lệnh đọc phải thành công. Với bản 16 MB, kết quả cuối là **16777216**. Đặt tên mới nếu đã sao lưu trước đó. Cất riêng bản sao vì có thể chứa mật khẩu Wi-Fi. Không đưa lên GitHub. Nếu thiết bị bật Secure Boot hoặc Flash Encryption, dừng và kiểm tra quy trình của nhà sản xuất. Không dùng tùy chọn ép ghi.

## 2. Nạp qua USB

1. Mở [ESP Tool](https://espressif.github.io/esptool-js/) bằng Chrome hoặc Edge trên máy tính. Chọn Connect ở phần Program, chọn đúng cổng USB và kiểm tra chip ESP32-S3.
2. Nếu chưa kết nối được, giữ BOOT, nhấn rồi thả RESET, sau đó thả BOOT. Chọn lại cổng nếu số cổng thay đổi. Thử giảm tốc độ xuống 115200 hoặc đổi cáp dữ liệu.
3. Dùng một dòng tệp, chọn **BinDesk_ES3C40P_v1.0.0_USB.bin** và đặt Flash Address **0x0**. Bỏ chọn Erase all. Các ô Flash Mode, Frequency và Size để Keep nếu có.
4. Chọn Program. Giữ cáp trong khi ghi. Sau khi xác minh thành công, ngắt kết nối phần mềm rồi nhấn RESET. Nếu chỉ thấy màn hình đen, kiểm tra lại đúng SKU và nguồn điện. Xem nhật ký USB CDC 115200 khi cần.
5. Máy sẽ hiện mặt Bin rồi mở Wi-Fi thiết lập. Nếu logo lộn ngược, nhấn nhanh BOOT khi máy đang chạy hoặc chọn Xoay 180° trên trang quản lý. Nếu cảm ứng lệch, giữ BOOT khoảng 3 giây và chạm theo 4 dấu. Không nhấn RESET trong khi căn chỉnh.

## 3. Ghép điện thoại

- Lần đầu, quét mã QR để vào mạng Bin-XXXX. Nếu điện thoại hỏi, chọn giữ kết nối dù mạng không có Internet. Mã QR lần đầu chỉ để nối Wi-Fi. Mở **http://192.168.4.1** trong trình duyệt, nhập PIN 6 số ở bên phải màn hình Bin.
- Gõ đúng tên và mật khẩu mạng Wi-Fi 2,4 GHz. Điểm phát tạm sẽ đóng. Xem kết quả trên màn hình Bin. Nếu kết nối lỗi, nhấn Wi-Fi trên màn hình để thử lại. Cấu hình cũ chỉ bị thay sau khi kết nối mới thành công.
- Sau khi kết nối, vuốt sang trang Cài đặt rồi chạm Wi-Fi hoặc Cập nhật để mở quản lý trên mạng nhà. Quét QR mới hoặc nhập địa chỉ IP hiện trên máy. Có thể dùng http://bin.local nếu thiết bị hỗ trợ mDNS. Phiên mở 10 phút. Rời trang trên Bin hoặc nhập sai PIN 5 lần sẽ đóng phiên.
- Chỉ dùng trang HTTP trên mạng tin cậy. Không chuyển tiếp cổng 80 ra Internet. Dùng mạng trực tiếp của Bin để nhập thông tin Wi-Fi. NVS lưu cấu hình trên bo, bản này không bật mã hóa flash.
- Có Internet, Bin tự đồng bộ giờ Việt Nam. Khi ngoại tuyến, dùng Đồng bộ giờ trên điện thoại để đặt giờ. Sau khi mất nguồn, giờ có thể cần đồng bộ lại.

## 4. Kiểm tra trên bàn

- Từ v1.2, vuốt ngang để chuyển 5 trang: **Khuôn mặt ← Trang chính → Thời tiết & Âm lịch → Tiện ích (Pomodoro / Hẹn giờ / Báo thức) → Cài đặt**. Năm chấm ở đáy cho biết đang ở trang nào. Ở Kiểm tra hoặc Nhắc nhở, vuốt sang phải để quay về Cài đặt.
- Trong **Cài đặt → Nhắc nhở**, bạn có thể bật/tắt nhắc uống nước, nhắc nghỉ mắt, chế độ ban đêm và độ sáng đêm. Trong **Cài đặt → Giao diện**, bạn đổi nhanh 5 bảng màu, 3 bố cục trang chính, âm lượng loa và độ sáng. Để chỉnh chi tiết (thanh trượt độ sáng/âm lượng, chọn thành phố thời tiết, đặt giờ báo thức/giờ đêm), mở trang quản lý trên điện thoại hoặc máy tính qua **Cài đặt → Wi-Fi**.
- Chạm mặt Bin để Bin cười và nhìn theo ngón tay. Giữ ngón tay trên mặt khoảng 1 giây để vuốt ve, Bin hiện mắt trái tim. Chạm liên tục 4 lần Bin sẽ ngạc nhiên.
- Khi không ai chạm, Bin tự chớp mắt, đảo mắt và thở nhẹ. Sau 3 phút Bin buồn ngủ và ngáp, sau 20 phút Bin ngủ và giảm đèn nền. Từ 22 giờ đến 6 giờ, Bin buồn ngủ sau 1 phút và ngủ sau 5 phút. Chạm một lần để đánh thức, lần chạm này không kích hoạt nút nào. Khi mất Wi-Fi, thỉnh thoảng Bin sẽ buồn.
- Chạm độ sáng phía trên bên phải trang chính, hoặc ô Độ sáng trong Cài đặt, để đổi mức. Độ sáng và chiều xoay được lưu.
- Trong Cài đặt, chạm Kiểm tra. Dải màu từ trái sang phải là đỏ, xanh lá, xanh dương, trắng, đen. Kiểm tra flash 16 MB và PSRAM 8 MB.
- Chạm Cảm ứng (hoặc ô Cảm ứng trong Cài đặt) để thử bốn điểm theo thứ tự. Nếu chạm không khớp, thử giữ BOOT 3 giây. Bài thử thoát sau 30 giây.
- Khi mở Kiểm tra, nói gần micro để quan sát thanh tín hiệu. Chạm Thử loa để phát hai nốt nhỏ từ loa phía sau. Không lưu hoặc truyền giọng nói. Thoát màn hình sẽ dừng I2S. Kiểm tra khả năng nghe trực tiếp vì máy không thể tự xác nhận loa phát ra âm thanh.
- Nếu màn hình IPS bị bóng mờ lưu ảnh, mở Kiểm tra → chạm **Xả ảnh** để chạy chu trình quét màu 20 giây (chạm màn hình để dừng sớm). Từ v1.1.3, Bin tự bật đảo cực 1-dot, dịch nhẹ giao diện mỗi phút và tự tắt màn hình (Sleep-In) sau 15 phút không chạm vào ban đêm (22h–6h).

## 5. Nạp bản tiếp theo qua Wi-Fi và GitHub

**Cách 1: Cập nhật trực tiếp từ GitHub (sau khi đã ghép khóa ký cố định)**
1. Chuyển kho `Bin308/BinDesk` sang Public và cài secret `BIN_SIGNING_PEM` trên GitHub để mọi bản phát hành dùng chung một khóa ký.
2. Khi Bin có Wi-Fi và đã đồng bộ giờ, Bin tự kiểm tra bản mới sau 15 giây (và mỗi 6 giờ). Nếu có bản mới, màn hình chính báo `Có bản mới vX.Y.Z`.
3. Vuốt sang **Cài đặt** → chạm **Cập nhật**. Bin tự tải `_OTA.bin` từ GitHub qua HTTPS, kiểm tra chữ ký rồi hiện màn hình xác nhận. Chạm **Cài đặt** để khởi động lại vào bản mới.

**Cách 2: Nạp tệp _OTA.bin từ điện thoại (dùng khi ghép khóa lần đầu hoặc cài bản thử)**
1. Tải gói **_OTA.bin** và **CONFIRM.txt** từ cùng một bản phát hành đáng tin cậy. Không dùng tệp USB, tệp ZIP hoặc tệp .ino.bin của Arduino.
2. Trên màn hình Bin, vuốt sang **Cài đặt** → chạm **Wi-Fi**. Kết nối điện thoại như phần 3. Chọn tệp cập nhật và nhập PIN. Chờ thiết bị kiểm tra gói.
3. Đối chiếu 20 ký tự trên thiết bị với **CONFIRM.txt** từ nguồn phát hành. Không dùng mã từ trang HTTP làm căn cứ duy nhất. Hủy nếu khác, không biết nguồn, hoặc không chủ động cập nhật.
4. Với khóa mới, chạm Tin và cài sau khi đã đối chiếu. Bin lưu dấu vân tay khóa khi khởi động và kiểm tra thành công. Với khóa đã ghép, chạm Cài đặt. Sau 2 phút không xác nhận, bản tải bị bỏ qua. Giữ nguồn ổn định đến khi máy khởi động xong.
5. Mở Kiểm tra để xem phiên bản. Chỉ cần nạp một lần bằng USB cho v1.0.0. Gói OTA cùng phiên bản dùng để thử đường cập nhật nếu cần.

Bản mới ghi vào vùng còn lại và chỉ chuyển vùng khởi động sau khi được xác nhận. Firmware yêu cầu bootloader quay về bản hợp lệ trước đó nếu bản OTA không vượt qua bước khởi động/kiểm tra cơ bản. Việc này không phát hiện mọi lỗi giao diện, âm thanh hay mạng. Nếu máy treo, thử RESET. Có thể cần USB để cứu máy hoặc thay đổi bảng phân vùng. Rollback OTA không khôi phục chương trình gốc trước khi cài Bin.

Nếu thực sự cần quay về chương trình gốc, chọn bản sao đủ 16 MB của **chính bo này** ở địa chỉ 0x0 trong ESP Tool. Thao tác ghi lại toàn bộ flash sẽ thay thế cả Bin và các cài đặt.

Tài liệu [esptool](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/esptool/basic-commands.html) · [OTA ESP32-S3](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/ota.html).
