# MTVI

![MTVI Wheel Mod](docs/mtvi-banner.png)

Mod lái xe bằng vô lăng cho GTA VI trên PC (bản port chơi offline). By Martin Phạm.

**[English](README.md)** · Miễn phí, cập nhật miễn phí · Giấy phép GPL-3.0

![Trang vô lăng trong game, bản Tequila](docs/ingame-wheel.jpg)

![Trang chọn bản port trong game, có đồng hồ neon](docs/ingame-port.jpg)

![Bảng chỉnh MTVI bằng tiếng Việt](docs/panel-vietnamese.png)

![Bảng chỉnh MTVI bằng tiếng Anh](docs/panel-english.png)

## Người đóng góp

<table><tr>
<td align="center" width="33%"><a href="https://github.com/MART1NVNNNN"><img src="https://github.com/MART1NVNNNN.png?size=120" width="80" alt="Martin Phạm"><br><b>Martin Phạm</b></a><br>Tác giả MTVI</td>
<td align="center" width="33%"><a href="https://github.com/maruyamajin"><img src="https://github.com/maruyamajin.png?size=120" width="80" alt="maruyamajin (mrmJin)"><br><b>maruyamajin (mrmJin)</b></a><br>Tác giả Wheel Bridge, MTVI dựa trên phần này</td>
<td align="center" width="33%"><a href="https://github.com/ikt32"><img src="https://github.com/ikt32.png?size=120" width="80" alt="ikt"><br><b>ikt</b></a><br>Tác giả Manual Transmission, MTVI dựa trên phần này</td>
</tr></table>

## Có gì trong này

- Hộp số tự động, bán tự động và số sàn có côn. Có số D, R, N, P gán vào nút trên vô lăng.
- Lực phản hồi vô lăng: mặt đường, bánh trượt, sang số, ABS, đánh lái lúc đứng yên.
- Đèn vòng tua trên vô lăng MOZA và Logitech.
- Đồng hồ tốc độ 5 mặt, thêm bộ neon 5 kiểu 7 màu, dời và đổi cỡ được, có đèn xi nhan, đèn chiếu gần, đèn pha.
- Camera ghế lái, theo dõi đầu qua opentrack, 8 góc quay phim trong xe.
- Bảng chỉnh riêng, tiếng Việt và tiếng Anh. Thanh nào cũng có nút về mặc định.

## Cần có trước

- Game đúng bản Xbox 1.0.2.1 chạy bằng port mà MTVI hỗ trợ: **VODKA, Larp More Better hoặc Tequila**. LarpSandwich và LarpCity cũng nhận ra được.
- [ViceHook](https://github.com/0x000NULL/vicehook/releases) nằm trong thư mục `mods` của game. Larp More Better 0.9 có sẵn ViceHook cạnh file game.
- **Không bắt buộc có Kerosene** từ bản 1.0. Có Kerosene thì MTVI hiện thêm trong F4 > Addons, không có thì MTVI tự chạy.
- Đang dùng Wheel Bridge thì tắt nó đi. Hai mod cùng điều khiển vô lăng sẽ giành nhau.

> MTVI mới chỉ được thử trên những bản port hiện có và được ghi ở đây. Port mới ra sau này, hoặc bản mới của một port, có thể phải chờ MTVI cập nhật mới chạy được.

## Cài đặt

Người mới thì làm theo [HUONG_DAN_CAI_VI.txt](HUONG_DAN_CAI_VI.txt), có từng bước cho từng bản port. Bản ngắn gọn:

- B1: Tắt game và launcher.
- B2: Giải nén hết file zip ra.
- B3: Chạy `INSTALL_MTVI.bat`. Bat tự tìm game, máy có nhiều bản thì gõ số để chọn.
- B4: Bat không thấy game thì kéo thư mục `mods` của game thả vào `INSTALL_MTVI.bat`.
- B5: Vào game, lên xe, bấm **End** (VODKA là **Page Down**). Lần đầu MTVI dẫn bạn cài vô lăng từng bước.

Đèn trên vô lăng MOZA cần tắt Pit House, vì phần mềm đó giữ cổng của vô lăng. Thử đèn ở **Vô lăng > Thử đèn vòng tua**.

## Cập nhật, gỡ, quay về bản cũ

- Cập nhật: tải bản mới rồi chạy `INSTALL_MTVI.bat`. Cài đặt của bạn được giữ nguyên, bản cũ được cất lại.
- Gỡ hoặc quay về bản trước: chạy `UNINSTALL_MTVI.bat` rồi gõ 1 hoặc 2.

## Đã thử tới đâu

| Bản port | Tình trạng |
|---|---|
| Tequila 0.7.1 | Đã chạy trong game, có Kerosene và không có Kerosene |
| Larp More Better 0.8.1, 0.9.0 | Đã chạy trong game với các bản MTVI trước |
| VODKA | Đã chạy trong game với các bản MTVI trước |
| LarpSandwich, LarpCity | Nhận ra được, mới thử ít |

| Thiết bị | Tình trạng |
|---|---|
| MOZA R3, bàn đạp SR-P Lite | Đã chạy trong game |
| MOZA khác | Chưa thử |
| Logitech, Thrustmaster, hãng khác | Chưa thử, cần người thử giúp |

Camera ghế lái, SimHub, theo dõi đầu, xe móp lái lệch và tay cầm vô lăng phần lớn mới thử bằng mô phỏng.

Gặp lỗi thì mở **Công cụ** trong bảng MTVI, đóng gói báo lỗi, rồi gửi file `MTVI_bao_loi.zip` vào mục **Issues**. Nhớ ghi bạn dùng bản port nào, vô lăng gì.

## Ghi công

- **ikt**, tác giả [Manual Transmission](https://github.com/ikt32/GTAVManualTransmission): nền tảng cách lái, lực vô lăng và hộp số. Dùng khi được anh đồng ý.
- **maruyamajin (mrmJin)**, tác giả [Wheel Bridge](https://github.com/maruyamajin/wheel-bridge): nhiều chức năng vô lăng, camera, mặt đồng hồ và âm thanh. GPL-3.0-or-later.
- **jackonick**, [Manual-6](https://github.com/jackonick/Manual-6): thông tin về hộp số trong game. GPL-3.0-or-later.

Danh sách đầy đủ ở [CREDITS.md](CREDITS.md).

## Giấy phép

GPL-3.0-or-later. Bạn được dùng, sửa và chia sẻ lại, miễn là giữ ghi công, kèm mã nguồn và giữ nguyên giấy phép này. Mã nguồn nằm trong thư mục `source`.

Mod do người chơi làm, không liên quan tới Rockstar Games hay Take-Two. Gói này không có file game và không có bản port nào. Chỉ dùng để chơi offline.
