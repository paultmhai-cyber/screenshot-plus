# Screenshot+

Tool chụp màn hình Windows kiểu Zalo: kéo chọn vùng, tăng/giảm/di chuyển
vùng, đánh dấu/ghi chú ngay cạnh vùng chọn, rồi chọn **Copy** (dán dạng
hình), **Lưu PNG** hoặc **Copy+Lưu**. Logo: **Sr.s+** — trong ô chụp xanh
dương sáng, xung quanh xám mờ, dấu + cam, vòng khoanh đỏ.

Screenshot+ là bản sửa tối thiểu từ **Flameshot**
(<https://github.com/flameshot-org/flameshot>), giữ lõi chụp/đánh dấu của
Flameshot. Mã nguồn mở, không bán, giấy phép **GPL-3.0-or-later** (xem
`LICENSE`). Mọi bản phát hành phải kèm mã nguồn tương ứng theo GPL.

## Cách dùng

- Phím tắt mặc định: **Ctrl+Alt+S** (đổi được trong Cài đặt → Phím tắt,
  áp dụng ngay, không cần khởi động lại). Không dùng phím Print Screen
  cố định.
- Kéo chuột chọn vùng; kéo các góc/cạnh để tăng/giảm vùng, kéo trong vùng
  để di chuyển.
- Thanh công cụ cạnh vùng chọn: bút, mũi tên, khoanh, chữ, làm mờ, số
  thứ tự, hoàn tác…
- Kết thúc chụp:
  - **Enter** hoặc nút Copy: copy hình vào bộ nhớ tạm, dán vào Zalo/chat
    sẽ hiện dạng hình.
  - **Ctrl+S** hoặc nút Lưu: lưu file **PNG** (chỉ PNG, không JPEG).
  - **Ctrl+Shift+S** hoặc nút Copy+Lưu: copy hình và lưu PNG cùng lúc.
  - **Esc**: hủy, không lưu gì.
- Không có tính năng tải ảnh lên mạng (Imgur đã khóa hẳn).

## Bản portable dùng nhiều máy (free)

Bản portable là file ZIP, không cần cài đặt và không cần quyền quản trị:

1. Giải nén ZIP ra một thư mục (ổ cứng hoặc USB) và **giữ nguyên cả thư
   mục** — đừng tách riêng file exe khỏi các file đi kèm.
2. Chạy `ScreenshotPlus.exe` trong thư mục đó.
3. Lần đầu chạy trên mỗi máy, Windows SmartScreen có thể cảnh báo vì bản
   build chưa ký số: bấm **More info → Run anyway**. Máy đó sẽ nhớ cho
   các lần sau.
4. Cấu hình đi theo thư mục: ZIP kèm sẵn file đánh dấu `portable.ini`
   cạnh exe, nên phím tắt/cài đặt được lưu vào `screenshot-plus.ini`
   ngay trong thư mục portable (kèm thư mục `history/`), mang sang máy
   khác hay đổi ký tự ổ USB vẫn giữ nguyên. Thư mục lưu ảnh mặc định là
   thư mục Pictures của từng máy; nếu chọn thư mục lưu nằm trong thư mục
   portable thì đường dẫn được lưu tương đối để dùng được mọi máy.
5. Muốn gỡ: tắt app rồi xóa cả thư mục portable. Không để lại cài đặt
   trong AppData.
6. Tự chạy khi mở máy (autostart) là tùy chọn **theo từng máy**: bật ở
   máy nào thì chỉ máy đó tự chạy, không mang theo sang máy khác.

Lưu ý: nếu thư mục portable nằm ở nơi không ghi được (ví dụ Program
Files hoặc USB khóa ghi), app tự chuyển sang lưu cấu hình trong AppData
của máy đó như bản installer. Muốn tự bật portable cho một bản sao bất
kỳ: tạo file trống tên `portable.ini` cạnh `ScreenshotPlus.exe` rồi chạy
lại app.

## Sống chung với Zalo

Screenshot+ **không chặn/hook phím của Zalo**.

- Zalo không chạy, hoặc đang ở màn hình đăng nhập: Screenshot+ dùng phím
  bình thường.
- Zalo đang chạy và có vẻ đã đăng nhập, mà phím Screenshot+ trùng
  **Ctrl+Alt+S** hoặc **Ctrl+Alt+A** của Zalo: Screenshot+ cảnh báo, gợi ý
  đổi sang **Ctrl+Alt+X**, và nhường phím cho Zalo. Trong lúc nhường,
  biểu tượng khay hệ thống đổi màu xám và bấm vào vẫn chụp được.
- Zalo thoát/đăng xuất: Screenshot+ tự lấy lại phím.
- Nếu phím bị ứng dụng khác giữ, Screenshot+ báo rõ thay vì im lặng.

Giới hạn đã biết: trạng thái đăng nhập của Zalo chỉ suy từ tiến trình và
cửa sổ chính (không đọc nội dung chat/tài khoản), nên khi không chắc,
Screenshot+ chọn nhường phím cho Zalo. Cần kiểm chứng trên máy Windows
thật với Zalo thật ở 3 trạng thái: không chạy / chưa đăng nhập / đã đăng
nhập.

## Ký số

Bản build hiện tại **chưa ký số**; Windows SmartScreen có thể cảnh báo khi
cài. Kế hoạch sau khi đưa mã nguồn lên GitHub: xin ký miễn phí cho mã
nguồn mở qua SignPath Foundation, hoặc chứng thư Certum Open Source.
Chưa mua chứng thư nào.

## Build Windows

GitHub Actions workflow `Screenshot+ Windows` build bằng MSVC/Qt 6 như
upstream và tạo artifact portable ZIP + installer MSI chưa ký.

Build thủ công (Windows, Qt 6, Visual Studio 2022):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_BUILD_TYPE=Release -DENABLE_IMGUR=OFF `
  -DDISABLE_UPDATE_CHECKER=ON -DUSE_PORTABLE_CONFIG=ON
cmake --build build --config Release
```

File chạy: `ScreenshotPlus.exe`.

## Nguồn gốc

- Lõi: Flameshot của flameshot-org và các cộng tác viên, GPL-3.0-or-later.
- Phần riêng Screenshot+: tên/logo Sr.s+, Copy+Lưu, Enter=Copy, khóa PNG,
  phím mặc định Ctrl+Alt+S, bỏ Print Screen cố định, logic nhường phím
  cho Zalo (`src/core/zalohotkeyguard.*`), giao diện tiếng Việt mặc định.
