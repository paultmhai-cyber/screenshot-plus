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
