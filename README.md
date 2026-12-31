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
- Giao diện rút gọn như Zalo, viền vùng chọn nét đứt xanh, tay nắm chấm
  xanh. **Thanh dọc đen** sát phải vùng chọn (thiếu chỗ thì sang trái)
  chỉ có 7 nút lớn: **Nhận diện chữ, Chữ (T), Bút vẽ, Hình, Che mờ,
  Chọn màu** (chấm tròn màu hiện tại) và **Hoàn tác**. Không còn pin,
  redo… phô riêng trên màn hình chụp.
- **Thanh hành động đen** dưới vùng chọn, căn phải như Zalo: **X hủy,
  Lưu PNG, Copy+Lưu, tick xanh lá** (copy/hoàn tất). Không có nút Copy
  trùng riêng.
- Bấm nút **Chọn màu** (vòng tròn trắng, chấm màu hiện tại ở giữa) mở
  **panel trắng bo góc** cạnh thanh dọc như Zalo: hàng trên đúng
  **4 màu** (đỏ, xanh lá, xanh dương, đen) cho chữ/bút/khung, hàng
  dưới là **thanh trượt** độ dày nét với núm màu hiện tại. Panel để ở
  hông vùng chọn (vùng lệch trái thì panel bên phải, lệch phải thì
  panel bên trái, luôn ưu tiên phía đủ chỗ và không che vùng chụp);
  với Chữ thanh trượt là cỡ chữ, với Che mờ là mức mờ. Màu và độ dày
  được nhớ cho lần chụp sau.
- **Bút vẽ / Highlight:** bấm nút **Bút vẽ** mở panel trắng cạnh thanh
  gồm **Bút vẽ** và **Highlight** (nét trong suốt tô nền chữ); chọn
  loại nào vẽ loại đó, nút trên thanh đổi icon theo loại đang chọn,
  màu 4 màu + thanh trượt độ dày 1–30 áp cho cả hai, mỗi loại nhớ độ
  dày riêng (highlight mặc định dày hơn). Highlight chỉ nằm trong
  panel này, không thêm nút riêng trên thanh dọc.
- **Hình như Zalo:** bấm nút **Hình** mở panel trắng cạnh thanh gồm
  **chữ nhật, mũi tên, tròn, đường thẳng, đánh số 1-2-3-4…**; chọn
  hình nào vẽ hình đó, đánh số thì bấm vào ảnh đặt số tăng dần, vòng
  số to/nhỏ theo thanh trượt độ dày hoặc kéo mép vòng số, hoàn tác
  xóa số cuối và số đếm lùi đúng,
  nút Hình trên thanh đổi icon theo hình đang chọn, màu + độ dày nét
  (1–30) áp chung. Mũi tên/tròn/đường thẳng chỉ nằm trong panel này,
  không phô riêng trên thanh dọc.
- **Kính lúp như Zalo:** khi kéo tạo vùng chọn hoặc kéo tay nắm
  giãn/di chuyển vùng, kính lúp hiện cạnh con trỏ (tự lật phía khi
  sát mép), phóng to khoảng 7 lần điểm ảnh tại con trỏ, chữ thập
  xanh qua tâm, thanh đen trên ghi tọa độ **(x,y)**; thả chuột thì
  ẩn, đang vẽ ghi chú thì không hiện.
- **Che mờ như Zalo:** chọn công cụ che mờ, kéo tạo khung mờ; khung còn
  chọn được, kéo trong khung để di chuyển, kéo tay nắm cạnh/góc để giãn
  4 chiều, phần trong khung luôn mờ theo khung mới. Tạo được nhiều khung;
  bấm ngoài khung để tạo khung mới, Delete xóa khung đang chọn,
  Ctrl+Z hoàn tác.
- Kết thúc chụp:
  - **Enter** hoặc tick xanh lá: copy hình vào bộ nhớ tạm, dán vào Zalo/chat
    sẽ hiện dạng hình.
  - **Ctrl+S** hoặc nút Lưu: lưu file **PNG** (chỉ PNG, không JPEG).
  - **Ctrl+Shift+S** hoặc nút Copy+Lưu: copy hình và lưu PNG cùng lúc.
  - **Esc**: hủy, không lưu gì.
- **Nhận diện chữ (OCR)** như nút trên cùng của Zalo: chọn vùng có chữ
  rồi bấm nút **Nhận diện chữ** ở đầu thanh dọc đen. Chữ nhận diện hiện
  trong panel trắng cạnh thanh, bấm **Copy chữ** để copy. OCR chạy
  **offline ngay trên máy** bằng engine sẵn có của Windows 10/11
  (Windows.Media.Ocr), không gửi ảnh đi đâu, không lưu ảnh xuống đĩa,
  và nhận diện trên vùng gốc chưa vẽ ghi chú. Ưu tiên tiếng Việt, máy
  không có gói tiếng Việt thì dùng ngôn ngữ hồ sơ/tiếng Anh. Nếu máy
  chưa có gói ngôn ngữ OCR nào, app báo rõ cách cài: **Settings →
  Time & language → Language & region → Add a language** → thêm
  **Tiếng Việt** (hoặc English) và cài thêm gói nhận diện chữ
  (OCR / Optical character recognition) trong tùy chọn của ngôn ngữ đó.
- Không có tính năng tải ảnh lên mạng (Imgur đã khóa hẳn).

## Bản portable dùng nhiều máy (free)

Bản portable là file ZIP, không cần cài đặt và không cần quyền quản trị:

1. Giải nén ZIP ra một thư mục (ổ cứng hoặc USB) và **giữ nguyên cả thư
   mục** — đừng tách riêng file exe khỏi các file đi kèm.
2. Chạy `ScreenshotPlus.exe` trong thư mục đó.
3. Lần đầu chạy trên mỗi máy, Windows SmartScreen có thể cảnh báo vì bản
   build chưa ký số: bấm **More info → Run anyway**. Cảnh báo có thể
   xuất hiện lại khi đổi máy, đổi thư mục hoặc tải bản build mới.
4. Cấu hình đi theo thư mục: ZIP kèm sẵn file đánh dấu `portable.ini`
   cạnh exe, nên phím tắt/cài đặt được lưu vào `screenshot-plus.ini`
   ngay trong thư mục portable, mang sang máy
   khác hay đổi ký tự ổ USB vẫn giữ nguyên. Thư mục lưu ảnh mặc định là
   thư mục Pictures của từng máy; nếu chọn thư mục lưu nằm trong thư mục
   portable thì đường dẫn được lưu tương đối để dùng được mọi máy.
5. Muốn gỡ: tắt app, **tắt autostart trong Cài đặt trước** (nếu đã bật
   ở máy đó), rồi xóa cả thư mục portable. Cấu hình portable nằm trong
   thư mục đó; tuy vậy Windows vẫn có thể còn dấu vết riêng của hệ điều
   hành (ví dụ mục autostart nếu chưa tắt, hoặc lịch sử SmartScreen).
6. Tự chạy khi mở máy (autostart) là tùy chọn **theo từng máy**: bật ở
   máy nào thì chỉ máy đó tự chạy, không mang theo sang máy khác.

Lưu ý: nếu thư mục portable nằm ở nơi không ghi được (ví dụ Program
Files hoặc USB khóa ghi), app tự chuyển sang lưu cấu hình trong AppData
của máy đó như bản installer; Cài đặt → Chung có ghi rõ đang ở chế độ
portable hay AppData kèm đường dẫn file cấu hình. Muốn tự bật portable
cho một bản sao bất kỳ: tạo file trống tên `portable.ini` cạnh
`ScreenshotPlus.exe` rồi chạy lại app. Ngược lại, chỉ xóa `portable.ini`
thì chưa tắt portable nếu `screenshot-plus.ini` vẫn còn cạnh exe (app
coi file cấu hình đó là dấu hiệu portable); muốn chuyển hẳn sang AppData
thì đổi tên/xóa cả hai file rồi chạy lại. Cấu hình cũ `flameshot.ini`
cạnh exe chỉ được chuyển sang `screenshot-plus.ini` một lần rồi đổi tên
thành `flameshot.ini.migrated`, xóa cấu hình mới không làm cấu hình cũ
sống lại.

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

GitHub Actions workflow `Screenshot+ Windows`
(`.github/workflows/screenshot-plus-windows.yml`) build bằng MSVC/Qt 6,
chạy unit test (`ctest`) và tạo artifact portable ZIP (exe,
`portable.ini`, DLL, `LICENSE`, `README.md` ở gốc ZIP) + installer MSI
chưa ký. Lưu ý: workflow cũ `Windows-pack.yml` của upstream vẫn còn
trong fork và cần tắt/sửa trên GitHub; đẩy file workflow qua ứng dụng
Muse bị GitHub chặn quyền workflow, nên file workflow mới phải đưa lên
GitHub bằng tay/Chrome. Chưa có run xanh thật thì chưa tuyên bố CI đạt.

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
