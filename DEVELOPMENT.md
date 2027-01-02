# Xây dựng và phát hành

Cài Arduino CLI 1.3.1, Python 3.10+, g++ C++17. Từ thư mục gốc chạy các lệnh sau. Trên Windows có thể thay python3 bằng py.

```sh
python3 -m pip install "cryptography>=44,<51"
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@3.2.0 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
python3 tools/build.py
```

Tệp xuất ở dist. Dùng --firmware-only nếu chưa có g++ để bỏ qua bài thử giao diện. Dùng --test-only để chạy riêng kiểm thử C++. Cài Playwright và Chromium rồi chạy python3 tests/web.py sau khi build để thử trang di động. Chạy node tests/relay.mjs với Node 20+ để kiểm tra tuyến tải bằng dữ liệu giả lập. Mẫu .ppm nằm trong build/test. Không cần thư viện LCD hoặc phông bên ngoài. Nếu cần dựng lại Glyphs.h, dùng Pillow và tools/make_font.py với Nunito_700Bold.ttf.

## Bảng phân vùng

Dùng ESP32S3 Dev Module, flash 16 MB, QIO 80MHz, OPI PSRAM, Hardware CDC and JTAG, USB CDC On Boot. Arduino CLI dùng preset app3M_fat9M_16MB để chọn bo. Tệp partitions.csv bên cạnh sketch **ghi đè** sơ đồ mặc định. Hai vùng ứng dụng có kích thước 0x600000, bắt đầu tại 0x10000 và 0x610000. Giới hạn dung lượng do CLI báo theo preset vẫn là 3 MiB. Script kiểm tra cả hai vùng trong bảng nhị phân và vị trí ứng dụng trong tệp gộp. Không thay bảng qua OTA v1.

## Xác minh và khôi phục

_USB.bin chứa bootloader + partition table + otadata + app0. _OTA.bin là gói riêng cho Bin với tiêu đề 224 byte. Các số được lưu theo little endian. Tiêu đề chứa mã đích 12 byte, số phiên bản, độ dài ứng dụng, SHA-256 của ứng dụng, khóa công khai P-256 dạng DER 91 byte, độ dài chữ ký, chữ ký ECDSA-SHA256 trên 143 byte đầu và phần đệm. Mã CONFIRM.txt là 20 ký tự đầu của SHA-256 trên 143 byte đó. Mã này ràng buộc phiên bản, khóa và hình ảnh ứng dụng. SHA256.txt là tổng kiểm tra toàn bộ từng tệp.

Chỉ cho phép ghép hoặc đổi khóa bằng tệp cục bộ và xác nhận trực tiếp trên máy sau khi so mã với nguồn phát hành tin cậy. Firmware kiểm tra chữ ký bằng mbedTLS và lưu dấu vân tay khóa trong NVS. Các gói tải qua cổng Internet bắt buộc dùng khóa đã ghép và phiên bản cao hơn. Gói cục bộ cho phép cài lại cùng phiên bản. Đây là xác thực cập nhật cấp ứng dụng. Không ghi eFuse, không bật Secure Boot.

Giữ verifyRollbackLater khi nâng Arduino. Arduino mặc định có thể xác nhận bản OTA quá sớm. Khoảng 6,5 giây sau lần khởi động thử, Bin kiểm tra cảm ứng, bộ nhớ, NVS, flash và khả năng mở giao diện thiết lập nếu chưa cấu hình mạng. Không yêu cầu Internet. Cần thử lỗi khởi động và quay lại bản trước trên bo thử. Chỉ kiểm tra phần mềm chưa thể xác nhận đường khôi phục trên thiết bị.

## Phát hành qua GitHub Actions

Sửa đồng thời BIN_VERSION và BIN_RELEASE trong firmware/BinDesk/Version.h. Số phiên bản bằng major × 10000 + minor × 100 + patch. Có thể đẩy tag dạng v1.3.1 khớp phiên bản hoặc chọn **Actions → Bin Desk firmware → Run workflow**. Trên nhánh main, để trống `release_tag` để chỉ tạo gói kiểm thử. Nhập đúng tag mới (ví dụ `v1.3.1`) để tạo tag và phát hành sau khi kiểm thử đạt. Kho công khai sẽ có bản phát hành công khai. Phát hành yêu cầu khóa ký cố định trong `BIN_SIGNING_PEM`.

Khi thiếu khóa ký, mỗi lần build dùng khóa dùng một lần trong bộ nhớ. Bản tiếp theo cần người dùng kiểm tra CONFIRM.txt và ghép lại qua OTA cục bộ. Để giữ khóa ổn định, tạo khóa P-256 trên máy riêng và lưu ngoài thư mục Git.

```sh
openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out ../bin-private.pem
```

Không ghi đè khóa cũ. Đặt BIN_SIGNING_KEY thành đường dẫn tới tệp PEM khi build tại máy. Với CI, dùng repository secret BIN_SIGNING_PEM chứa PEM, chỉ giao quyền tạo tag cho người tin cậy. Giữ bản sao khóa an toàn, tuyệt đối không commit khóa. Cài một bản ký bằng khóa ổn định qua OTA cục bộ và xác nhận trên máy trước khi dùng cổng Internet.

## Cổng tải riêng qua Internet, tùy chọn

Đường OTA cục bộ không cần máy chủ. Để Bin kiểm tra GitHub Releases qua HTTPS, có thể triển khai tools/relay.mjs dưới dạng Cloudflare Worker do chủ kho quản lý. Chưa triển khai máy chủ trong v1.0.0. Cấu hình hai Worker secrets, không đưa vào mã.

- GH_READ_TOKEN là token cho riêng Bin308/BinDesk, quyền Contents chỉ đọc.
- BIN_READ_KEY gồm 48 chữ số hex ngẫu nhiên viết thường. Dùng openssl rand -hex 24 trên máy riêng. Giữ kín liên kết, không ghi đường dẫn vào nhật ký chia sẻ và đổi khóa khi cần.

Khi Bin đã ghép khóa, kết nối Wi-Fi tin cậy và đồng bộ giờ, vào trang quản lý → Cập nhật qua Internet. Nhập https://ten-worker.tai-khoan.workers.dev/ theo sau bởi BIN_READ_KEY. Đường dẫn cho phép tải gói OTA riêng tư, chỉ dùng trên mạng tin cậy vì điện thoại gửi nó tới Bin qua HTTP nội bộ. Trang không lưu đường dẫn. Không nhập token GitHub vào thiết bị. Sau khi kiểm tra chữ ký, Bin vẫn yêu cầu chạm xác nhận. Chưa có cập nhật nền tự động.

Tham khảo [GitHub release assets](https://docs.github.com/en/rest/releases/assets) và [HTTPS OTA](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/esp_https_ota.html).
