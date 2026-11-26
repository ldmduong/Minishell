# Kế hoạch hoàn thiện Minishell

## 1. Mục tiêu và căn cứ

Hoàn thiện Minishell phục vụ bài tập lớn môn Hệ điều hành: mô phỏng chu trình REPL, phân tích lệnh, thực thi tiến trình, chuyển hướng I/O, pipeline và xử lý tín hiệu trên Linux/WSL2. Tận dụng mã hiện có, ưu tiên kiểm chứng chức năng và hoàn thiện các phần còn thiếu. Theo yêu cầu bổ sung của người dùng, sản phẩm cần có giao diện terminal đẹp, nhất quán và dễ dùng.

Tài liệu nguồn:

- [Báo cáo bài tập lớn](../document/HDH_BTL%20%281%29.docx): mục tiêu, phân công, yêu cầu chức năng, thiết kế module và công cụ kiểm thử tại Chương 1–2.
- [Slide thiết kế Minishell](../document/HDH_PPTX.pdf): cơ chế cốt lõi tại trang 4–12, bốn nhóm chức năng tại trang 13, kiến trúc tại trang 14 và lộ trình bốn bước tại trang 15. Số trang tính theo thứ tự trang PDF.

Kế hoạch được đối chiếu với mã nguồn ngày 19/11/2026. Trạng thái “đã có” bên dưới chỉ xác nhận có mã triển khai, chưa xác nhận build hoặc kiểm thử thành công. Các checkbox là công việc nghiệm thu còn phải thực hiện.

## 2. Phạm vi

### Chức năng cần đáp ứng

- REPL: nhận lệnh, hiển thị kết quả/lỗi, tiếp tục phiên và thoát bằng `exit` hoặc EOF.
- Giao diện terminal: prompt có thư mục hiện tại, màu nhấn nhất quán, trợ giúp dễ đọc và thông báo trạng thái rõ ràng; hiển thị tốt khi thay đổi kích thước cửa sổ.
- Parser: khoảng trắng, tab, nháy đơn/đôi, escape, toán tử `<`, `>`, `>>`, `|` và `&` cuối dòng; báo lỗi cú pháp rõ ràng.
- Builtin: `cd`, `pwd`, `exit`, `help`, `history`, tạo/xóa thư mục, thao tác tệp, `clear` và màu terminal. Dùng lệnh ngoài `ls` để liệt kê tệp.
- Lệnh ngoài: `fork`, `execvp`, `waitpid`; giữ shell hoạt động khi chương trình con lỗi.
- Chuyển hướng và pipeline nhiều tầng; đóng descriptor không dùng và khôi phục I/O sau builtin.
- Tiến trình và tín hiệu: xem danh sách, gửi tín hiệu, chạy nền, xử lý Ctrl+C/Ctrl+Z và thu hồi tiến trình con.
- Script: đọc tệp và thực thi tuần tự các lệnh; giữ khả năng `if`, `for`, hàm và đối số đã có.
- Chất lượng: không làm sập shell khi nhập sai; kiểm tra riêng memory leak, rò rỉ descriptor, tiến trình zombie và orphan theo Mốc 4B; có log và tiêu chí đạt cho từng nhóm.
- Môi trường: C++17, CMake/Make, Linux/WSL2; Docker và CI theo báo cáo.

### Giới hạn của đợt hoàn thiện

Chưa mở rộng sang shell POSIX đầy đủ, nhóm lệnh, `&&`, `||`, autocomplete, thư viện readline/ncurses hoặc bộ lệnh `jobs`/`fg`/`bg`. Các tiện ích đã có như alias, bookmark, đổi cơ số, luồng và lập lịch được giữ lại và kiểm tra hồi quy; không thêm tiện ích mới.

### Định hướng giao diện

Yêu cầu “giao diện đẹp” được triển khai cho terminal Linux/WSL2 của Minishell. Dùng ANSI và line editor hiện có, giữ giao diện gọn, không cần thư viện giao diện hay font biểu tượng riêng.

- **Phong cách:** chữ monospace của terminal, khoảng cách thoáng, màu nền theo terminal của người dùng. Dùng cyan/xanh lam làm điểm nhấn; kiểm tra độ dễ đọc trên cả nền sáng và tối.
- **Chào mừng:** hiển thị một dòng `MINISHELL | ET4291 | Go help de xem lenh` khi mở phiên tương tác; không lặp lại sau mỗi lệnh.
- **Prompt:** hiển thị tên shell và thư mục hiện tại; rút gọn thư mục home thành `~`. Sau lệnh thất bại, thêm `[exit N]` để người dùng biết mã lỗi; khi thành công bỏ nhãn này.
- **Màu sắc:** tên shell cyan, đường dẫn xanh lam, trạng thái hoàn tất xanh lá, cảnh báo vàng, lỗi đỏ. Luôn có nhãn chữ đi kèm trạng thái và reset màu sau phần được trang trí.
- **Trợ giúp:** giữ nhóm lệnh đã có, làm nổi tên nhóm, căn tên lệnh/cú pháp và mô tả để dễ quét; xuống dòng khi cửa sổ hẹp.
- **Thông báo:** thống nhất cách trình bày lỗi, tác vụ nền và lịch chạy; thông báo tiến trình hoàn tất không được làm mất dòng người dùng đang gõ.
- **Tương thích:** chỉ tự động trang trí khi đầu vào và đầu ra là TTY, terminal không phải `TERM=dumb` và người dùng không đặt `NO_COLOR`. Chế độ chữ thuần vẫn đủ thông tin; đầu ra pipe, redirect và script không có banner, prompt hoặc màu trang trí tự động.
- **Bố cục:** prompt một dòng, rút gọn đường dẫn dài khi cần; không tự đổi kích thước cửa sổ hoặc xóa lịch sử cuộn. Nội dung lệnh ngoài giữ nguyên.

Phác thảo nội dung, màu sắc áp dụng theo quy ước trên:

```text
MINISHELL | ET4291 | Go help de xem lenh

minishell ~/minishell $ pwd
/home/user/minishell
minishell ~/minishell $ lenh_khong_ton_tai
minishell: lenh_khong_ton_tai: không tìm thấy lệnh
minishell ~/minishell [exit 127] $
```

## 3. Hiện trạng và phần việc còn lại

| Hạng mục | Hiện trạng trong repository | Việc cần làm |
| --- | --- | --- |
| REPL và lịch sử | Đã có trong `src/core/shell.cpp`, `line_editor.cpp` | Kiểm chứng nhập tương tác, EOF, Ctrl+C và đầu vào từ tệp/pipe |
| Giao diện terminal | Prompt cố định `minishell$ `; đã có ANSI, lệnh `color` và trợ giúp theo nhóm | Thiết kế prompt theo thư mục/trạng thái, thống nhất màu và bố cục; kiểm tra terminal hẹp và chế độ chữ thuần |
| Parser | Đã có `Command`, `Redirect`, `Pipeline` và parser test | Bổ sung ca biên còn thiếu, giữ thứ tự chuyển hướng |
| Thực thi và pipeline | Đã có trong `src/core/executor.cpp` | Kiểm tra mã thoát, lỗi system call, pipeline dài và đóng descriptor |
| Builtin | Đã đăng ký qua `Registry` | Kiểm chứng tác động tới trạng thái shell cha và thông báo lỗi |
| Tiến trình nền và tín hiệu | Đã có process group, xử lý terminal và thu hồi bằng `waitpid` | Kiểm chứng thu hồi cả khi shell chờ nhập; đối chiếu thiết kế JobTable trong báo cáo |
| Memory leak và descriptor | Có hướng dẫn Valgrind; chưa có target `memcheck` | Kiểm tra đường đi thành công/lỗi, tổng hợp log từng PID và so sánh descriptor với baseline |
| Zombie và orphan | Có reaper; chưa thấy bước dọn tác vụ còn chạy khi `Shell::run()` kết thúc | Thêm test vòng đời tiến trình, theo dõi PID/PGID thuộc shell và dọn khi thoát có kiểm soát |
| Script và tiện ích | Đã có triển khai và một số ca tích hợp | Chạy hồi quy, ghi đúng giới hạn cú pháp hiện tại |
| Kiểm thử | CTest đăng ký `parser`, `shell_integration`, `ctrl_c` | Chạy baseline; bổ sung ca theo rủi ro thực tế |
| Tệp unit test bổ sung | `test_variables.cpp`, `test_alias.cpp`, `test_base_conversion.cpp` đang rỗng | Ưu tiên bổ sung vào test tích hợp hiện có khi đủ; không coi tệp rỗng là test |
| Build | C++17, `-Wall -Wextra`; Makefile có build/run/clean/rebuild | Bổ sung `-Werror`, target `test` và `memcheck` theo báo cáo |
| Docker | `docker/Dockerfile` và `docker/docker-compose.yml` đang rỗng | Hoàn thiện Dockerfile tối thiểu; chưa cần Compose cho một chương trình CLI |
| CI | `.github/workflows/ci.yml` đang rỗng | Thêm build và CTest trên Linux khi push/pull request |
| Tài liệu | README có hướng dẫn; báo cáo mô tả cả phần dự kiến | Đồng bộ mô tả với kết quả thực nghiệm và công cụ thực sự chạy được |

## 4. Thứ tự thực hiện

Giữ bốn bước kỹ thuật trong tài liệu: REPL → Parser → API hệ thống → cơ chế nâng cao. Với repository hiện tại, mỗi bước là một mốc rà soát và nghiệm thu; sửa mã khi kiểm tra phát hiện thiếu hoặc sai, đồng thời bổ sung giao diện tại Mốc 4A và kiểm tra tài nguyên/vòng đời tiến trình tại Mốc 4B theo yêu cầu mới.

### Mốc 0 Chuẩn bị và ghi nhận baseline

- [ ] Chuẩn bị Linux/WSL2 với trình biên dịch C++17, CMake ≥ 3.16, Make, procps và Valgrind.
- [ ] Build và chạy ba test CTest đang đăng ký; lưu lỗi và kết quả ban đầu.
- [ ] Xác nhận danh sách chức năng bắt buộc theo hai tài liệu, tách khỏi hướng phát triển tương lai.

Hoàn thành khi có cách tái hiện kết quả build/test trên môi trường đích và danh sách lỗi cụ thể cần xử lý.

### Mốc 1 Nghiệm thu REPL và builtin cơ bản

- [x] Kiểm tra prompt, dòng trống, comment, EOF, lịch sử và mã thoát `exit`.
- [x] Kiểm tra `cd`, `pwd`, `help`, thao tác thư mục/tệp và thông báo lỗi qua stderr.
- [x] Xác nhận builtin thay đổi trạng thái như `cd` chạy trong shell cha khi là lệnh đơn foreground; chạy trong pipeline/nền không đổi trạng thái shell cha.

Nghiệm thu trên WSL với bản Debug. Hai ca `shell_integration` và `ctrl_c` đã đạt, gồm các kiểm tra mới cho REPL và cách ly trạng thái builtin.

Phạm vi khi cần sửa: `src/core/shell.cpp`, `line_editor.cpp`, `registry.cpp`, các builtin liên quan, header tương ứng và test tích hợp/PTY hiện có.

Hoàn thành khi shell tiếp tục nhận lệnh sau đầu vào sai và trạng thái thư mục/phiên đúng sau mỗi builtin.

### Mốc 2 Nghiệm thu tokenizer và parser

- [x] Kiểm tra đối số chứa khoảng trắng, đối số rỗng, nháy đơn/đôi, escape và toán tử viết sát nhau như `cat<in.txt|grep x>>out.txt`.
- [x] Kiểm tra các lỗi: thiếu dấu nháy đóng, thiếu tên tệp chuyển hướng, pipe ở đầu/cuối và `&` không nằm cuối dòng.
- [x] Giữ danh sách `Command::redirects` theo thứ tự nhập; không thu gọn thành một đường dẫn làm mất tác dụng của các chuyển hướng trước đó.
- [x] Bổ sung ca còn thiếu vào `tests/unit/test_parser.cpp`; chỉ sửa parser khi có lỗi được tái hiện.

Nghiệm thu trên WSL với bản Debug. `parser`, `shell_integration` và `ctrl_c` đạt. Đã sửa escape dấu `$` trong nháy kép và giữ tab khi nhập tương tác.

Phạm vi khi cần sửa: `include/minishell/core/parser.h`, `src/core/parser.cpp`; rà lại caller trong shell và script nếu thay đổi hợp đồng phân tích.

Hoàn thành khi câu lệnh hợp lệ tạo đúng đối số/cấu trúc lệnh, còn câu lệnh sai bị chặn trước khi thực thi.

### Mốc 3 Nghiệm thu thực thi lệnh ngoài

- [x] Kiểm tra lệnh tìm qua `PATH`, đường dẫn trực tiếp, lệnh không tồn tại và tệp không được phép thực thi.
- [x] Xác nhận `argv` kết thúc bằng null, shell chờ đúng tiến trình foreground và trả đúng mã thoát.
- [x] Kiểm tra xử lý lỗi `fork`, `execvp`, `waitpid` và tín hiệu ngắt; không để tiến trình con lỗi làm kết thúc shell cha.

Nghiệm thu trên WSL với bản Debug. Test tích hợp xác nhận mã 126/127, mã lệnh cuối pipeline và xử lý giới hạn descriptor. Ca giả lập syscall trong thư mục tạm xác nhận phục hồi sau `fork` lỗi và `waitpid` trả EINTR/ECHILD.

Phạm vi khi cần sửa: `src/core/executor.cpp`, header executor, caller trong shell và test tích hợp.

Hoàn thành khi lệnh ngoài thành công/thất bại đều để shell ở trạng thái có thể tiếp tục sử dụng; các mã 126/127 và mã thoát lệnh cuối được kiểm chứng.

### Mốc 4 Nghiệm thu I/O pipeline tín hiệu và script

- [x] Kiểm tra `<`, `>`, `>>`, nhiều chuyển hướng liên tiếp và chuyển hướng cho builtin; stdout/stdin phải được khôi phục sau lỗi.
- [x] Kiểm tra pipeline một và nhiều tầng, dữ liệu lớn hơn bộ đệm pipe, EOF và giới hạn descriptor; không chờ từng lệnh trước khi khởi chạy phần còn lại của pipeline.
- [x] Kiểm tra `sleep 1 &` trả prompt ngay; thu hồi tiến trình con khi hoàn tất cả lúc shell đang chờ nhập.
- [x] Kiểm tra Ctrl+C tại prompt, khi chạy lệnh, pipeline và script; Ctrl+Z trả terminal về shell và có thể tiếp tục tiến trình bằng cơ chế hiện có.
- [x] Đối chiếu Job Table trong báo cáo. Executor theo dõi PID/PGID của tiến trình con trực tiếp và xóa mục khi thu hồi. README mô tả cách triển khai và giữ `jobs`/`fg`/`bg` trong hướng phát triển.
- [x] Chạy hồi quy script, alias, môi trường, bookmark, lập lịch và tiện ích đã có; bổ sung một ca tái hiện cho mỗi lỗi được sửa.
- [x] Thực hiện bộ kiểm tra memory leak, descriptor, zombie và orphan tại Mốc 4B sau khi các ca chức năng ổn định.

Các ca chức năng Mốc 4 đã đạt trên WSL. Pipeline truyền đúng 2 MiB, shell lấy lại terminal sau Ctrl+C/Ctrl+Z, nhóm đã dừng tiếp tục bằng `resume --group`. Kết quả kiểm tra tài nguyên nằm ở Mốc 4B.

Phạm vi khi cần sửa: executor, line editor, builtin tiến trình/script liên quan, header tương ứng, `tests/run_all.sh`, `tests/test_ctrl_c.cpp` và fixture trong `tests/scenarios/`.

Hoàn thành khi các ca I/O, tiến trình và tín hiệu không gây treo, mất quyền điều khiển terminal hoặc bỏ sót tài nguyên trong phạm vi đã kiểm tra.

### Mốc 4A Hoàn thiện giao diện terminal

- [x] Áp dụng định hướng giao diện: dòng chào, prompt theo thư mục, nhãn mã lỗi và bảng màu thống nhất. Cập nhật thư mục sau `cd`/bookmark và trạng thái sau lệnh; dùng mã kết quả hiện có.
- [x] Chỉnh bố cục `help`, `history` và thông báo tác vụ nền/lập lịch; giữ nội dung và mã thoát của lệnh.
- [x] Bật/tắt màu trang trí theo TTY, `TERM` và `NO_COLOR`; reset màu khi trả quyền điều khiển cho chương trình con và khi thoát shell.
- [x] Rà phần vẽ lại dòng: mã ANSI không chiếm cột hiển thị; đường dẫn dài, dòng nhập xuống hàng và resize không làm lệch con trỏ. Giữ hành vi phím mũi tên, Home/End, Delete và Ctrl+C.
- [x] Cập nhật các điểm chờ prompt trong test PTY `ctrl_c`. Test kiểm tra prompt sau đổi thư mục/lệnh lỗi và thông báo nền khi đang nhập.
- [x] Kiểm tra đầu ra không tương tác và redirect không có phần trang trí tự động; kiểm tra chế độ `NO_COLOR`, `TERM=dumb` và lệnh `color reset`.
- [x] Kiểm tra ở 40, 80 và 120 cột bằng PTY. Đã xem [ảnh minh họa](../document/terminal-preview.png) dựng từ đầu ra thật với hai bảng màu nền sáng và tối, rồi đưa vào README.

Build Debug và các ca chức năng/tín hiệu đạt trên WSL. Memcheck ghi 0 lỗi trong 4 báo cáo cho PTY và batch. Tại thời điểm nghiệm thu Mốc 4A, CTest còn báo `process_orphans`.

Phạm vi khi triển khai: `src/core/shell.cpp`, `include/minishell/core/shell.h`, `src/core/line_editor.cpp`, builtin trợ giúp/lịch sử/màu, phần in thông báo trong executor và scheduler, test PTY/tích hợp cùng ví dụ prompt trong README. Tái sử dụng cơ chế ANSI/terminal hiện có, chỉ bổ sung phần cần thiết.

Hoàn thành khi giao diện đạt phác thảo, dễ đọc ở các kích thước đã kiểm tra, thao tác nhập không bị lệch và toàn bộ test chức năng/tín hiệu vẫn đạt.

### Mốc 4B Kiểm tra memory leak zombie và orphan

**Phân biệt lỗi:** memory leak là vùng nhớ bị mất khả năng giải phóng; zombie là tiến trình đã kết thúc nhưng cha chưa thu nhận trạng thái bằng `wait`/`waitpid`; orphan là tiến trình còn sống sau khi cha kết thúc và được hệ thống nhận nuôi. Bộ nhớ hoặc descriptor được hệ điều hành thu hồi khi tiến trình chết không thay thế việc kiểm tra rò rỉ trong phiên shell dài.

#### Bộ nhớ và descriptor

- [x] Build Debug, chạy Valgrind với `--leak-check=full`, `--show-leak-kinds=all` và lượt kiểm tra `--track-fds=yes`. `make memcheck` lưu log riêng theo PID và tách chương trình ngoài khỏi mã Minishell.
- [x] Chạy các ca builtin, parser lỗi, `exec` thất bại, redirect thất bại, pipeline nhiều tầng, script lồng nhau, tác vụ nền, schedule/cancel và thoát shell. Tổng hợp log của shell và các tiến trình con có báo cáo.
- [x] Chạy 1.000 lượt lệnh và pipeline trong cùng phiên. Lấy baseline sau khởi tạo, kiểm tra tập descriptor qua `/proc/<pid>/fd` ở cuối mỗi đợt khi các con đã được thu hồi.
- [x] Memcheck đạt với cả ba loại lost bằng 0 trong các báo cáo hoàn tất. Cấp phát `still reachable` ở các đường con dùng `_exit` là vùng nhớ còn tham chiếu từ tiến trình cha, thư viện và khung thực thi.
- [x] Descriptor trở về baseline sau từng đợt. Kiểm chứng thêm bộ đọc log có báo lỗi khi cố ý để mất bộ nhớ hoặc mở descriptor thừa.

#### Tiến trình zombie

- [x] Kiểm thử lệnh nền kết thúc gần nhau, pipeline nền, lệnh không tồn tại, lịch chạy hoàn tất/hủy và tiến trình bị ngắt bằng tín hiệu.
- [x] Kiểm thử khi shell chờ prompt, đang chờ foreground, đọc đầu vào batch và sau Ctrl+C/Ctrl+Z rồi tiếp tục tác vụ.
- [x] Ghi PID/PPID/PGID và thời điểm bắt đầu từ `/proc`. Poll tối đa 5 giây để theo dõi thu hồi, kể cả khi PID đã đổi cha.
- [x] Reaper thu hồi các con đã kết thúc sau thông báo SIGCHLD, thử lại `waitpid` khi EINTR và giữ mã thoát của lệnh foreground. Các ca nhiều tiến trình kết thúc và giữ mã 23 đã đạt.
- [x] Không còn zombie của ca thử sau hạn chờ. Lặp nhiều đợt không làm tiến trình tồn đọng tăng.

#### Tiến trình orphan và chính sách thoát

- [x] Khi `exit`, EOF/Ctrl+D, SIGHUP hoặc SIGTERM đóng phiên, shell kết thúc và thu hồi tác vụ nền, pipeline, tiến trình bị dừng và lịch chạy chưa tới hạn.
- [x] Cleanup ở luồng chính dùng PID/PGID đã xác nhận còn thuộc shell. Gửi SIGTERM và SIGCONT, chờ tối đa 300 ms, rồi gửi SIGKILL nếu cần và chờ thu hồi thêm tối đa 1 giây. Signal handler chỉ báo yêu cầu thoát.
- [x] Với các đường thoát, kiểm tra PID đã ghi của cả pipeline, tác vụ nền, tác vụ dừng và lịch chờ. Bổ sung tiến trình cháu, nhóm đã mất trưởng nhóm và SIGTERM khi shell đang chờ foreground.
- [x] Test runner là subreaper có timeout, ghi danh tính tiến trình và tự thu dọn các tiến trình thử nếu kiểm tra thất bại.
- [x] Tất cả ca thoát có kiểm soát đạt. Xác nhận tác vụ đang dừng thực sự chạy handler SIGTERM sau SIGCONT, và tác vụ bỏ qua SIGTERM được kết thúc.
- [x] Ca SIGKILL xác nhận test subreaper nhận nuôi tác vụ còn sống và tự thu dọn. README dùng `docker run --init`, Compose dùng `init: true`. Tác vụ chủ động tách nhóm hoặc phiên nằm ngoài phạm vi dọn nhóm.

Phạm vi khi cần sửa: vòng đời shell và header tương ứng, executor/reaper và các caller, signal handler trong shell/line editor, scheduler cùng danh sách tác vụ sở hữu, test tích hợp/PTY, `CMakeLists.txt`, `Makefile`, CI và hướng dẫn Docker. Các assertion về tiến trình được bổ sung vào bộ test hiện có; `make memcheck` chạy bộ ca tài nguyên có đầu vào hữu hạn và kiểm tra log.

Hoàn thành khi cả ba nhóm kiểm tra đều có kết quả đạt, log theo PID và bằng chứng cleanup; chạy lại CTest và test giao diện sau mọi thay đổi quản lý tiến trình.

Nghiệm thu trên WSL với bản Debug: **6/6 CTest đạt**, 1.000 lượt lệnh/pipeline giữ tập descriptor ở baseline và `make memcheck` không báo lỗi. Compose đọc được cấu hình. Chưa chạy image vì Docker Engine không kết nối được.

### Mốc 5 Hoàn thiện công cụ và bàn giao

- [x] Thêm `make test` gọi CTest sau build, gồm assertion zombie/orphan. Dùng lại `make memcheck` của Mốc 4B để kiểm tra bộ nhớ và descriptor.
- [x] Bổ sung `-Werror` trong cấu hình biên dịch của dự án và xử lý cảnh báo phát sinh.
- [ ] Viết Dockerfile dùng Ubuntu 22.04 theo gợi ý báo cáo, cài công cụ cần thiết, build, chạy CTest và hỗ trợ chạy shell với terminal tương tác.
- [ ] Hoàn thiện `.github/workflows/ci.yml`: build, CTest và memcheck trên Linux khi push/pull request; đặt timeout phù hợp dưới Valgrind, lưu log tài nguyên kể cả khi thất bại. Memory leak, descriptor tăng tích lũy, zombie hoặc orphan ngoài chính sách phải làm CI thất bại. Chỉ thêm kiểm tra định dạng khi đã thống nhất công cụ/cấu hình.
- [ ] Cập nhật README và tài liệu nguồn cho khớp lệnh, cấu trúc dữ liệu, Docker, CI và kết quả kiểm thử thực tế.
- [ ] Chuẩn bị demo ngắn: giao diện và `help` → `cd` → lệnh ngoài → redirect → pipeline → chạy nền → Ctrl+C → script.

Hoàn thành khi người khác có thể build, test và chạy demo từ checkout sạch theo hướng dẫn, cả trên Linux/WSL2 và Docker.

## 5. Ma trận nghiệm thu

| Nhóm | Ca kiểm tra tiêu biểu | Kết quả cần đạt |
| --- | --- | --- |
| REPL | Dòng trống, comment, EOF, `exit 7` | Không treo; thoát đúng mã; không in prompt khi đọc từ pipe/tệp |
| Giao diện | Mở phiên, đổi thư mục, lệnh lỗi, `help`; cửa sổ 40/80/120 cột | Dòng chào chỉ xuất hiện một lần; prompt/thư mục/mã lỗi đúng; bố cục rõ và con trỏ không lệch |
| Màu và chế độ chữ thuần | Nền sáng/tối, `NO_COLOR`, `TERM=dumb`, pipe/redirect | Dễ đọc, trạng thái có nhãn chữ, màu được reset; không có trang trí tự động trong đầu ra không tương tác |
| Trạng thái | `cd /`, `pwd`, `cd -`; builtin trong pipeline | Shell cha đổi thư mục đúng; tiến trình con không làm đổi trạng thái cha |
| Parser | `mkdir "Thu muc moi"`, `echo ""`, nháy chưa đóng | Giữ đúng đối số; lỗi cú pháp có thông báo và không chạy lệnh |
| Lệnh ngoài | `ls`, lệnh giả, tệp thiếu quyền thực thi | Thực thi đúng; lỗi rõ ràng, mã 127/126 phù hợp |
| Redirect | Ghi đè/nối thêm, tệp đầu vào thiếu, đường dẫn rỗng, builtin lỗi ghi | Đúng nội dung/thứ tự; không chạy lệnh khi thiết lập I/O thất bại; khôi phục I/O |
| Pipeline | `cat file.txt \| grep text \| wc -l`; pipeline dài/dữ liệu lớn | Kết quả đúng; không deadlock; đóng descriptor thừa |
| Chạy nền | `sleep 1 &`, nhiều tiến trình nền, chờ tại prompt | Prompt trả ngay; nhận kết thúc và thu hồi tiến trình con |
| Tín hiệu | Ctrl+C tại prompt/lệnh/pipeline/script, Ctrl+Z, Ctrl+D | Shell còn dùng được; terminal được trả lại; EOF được xử lý đúng |
| Script | Tệp hợp lệ, thiếu tệp, sai cú pháp, ngắt giữa chừng | Đúng thứ tự và đối số; báo lỗi; dừng đúng trường hợp đã công bố |
| Memory leak | Lệnh/pipeline/script, đường đi lỗi và 1.000 lượt lặp dưới Valgrind | Không lỗi truy cập bộ nhớ; lost definite/indirect/possible bằng 0 trong log từng PID; giải thích `still reachable` |
| Descriptor | Đo `/proc/<pid>/fd` sau từng đợt và xem log Valgrind | Trở về baseline sau khi thu hồi tác vụ, không tăng tích lũy |
| Zombie | Nhiều tác vụ kết thúc cùng lúc, prompt rảnh, foreground, cancel và tín hiệu | Không còn tiến trình `Z` thuộc ca test sau tối đa 5 giây trong test thường; mã thoát foreground vẫn đúng |
| Orphan | Thoát bằng `exit`, EOF, SIGHUP/SIGTERM khi còn nền/pipeline/stopped/schedule | Không còn tác vụ thuộc quyền quản lý bị bỏ lại; test theo dõi PID/PGID cả sau khi PPID đổi |
| Thoát không thể cleanup | SIGKILL/crash, Docker với init | Ghi đúng giới hạn; init/subreaper nhận nuôi và thu hồi khi con kết thúc, test runner dọn tác vụ còn sống |
| Công cụ | Checkout sạch, Docker build/run, workflow CI | Hướng dẫn chạy được; build/test lỗi phải làm bước kiểm tra thất bại |

Chỉ đối chiếu với Bash ở phần cú pháp chung mà Minishell cam kết hỗ trợ. Với builtin riêng và thông tin hệ thống thay đổi theo thời gian, kiểm tra hành vi/định dạng thay vì so sánh nguyên văn đầu ra.

## 6. Lệnh kiểm chứng

Chạy tại thư mục gốc dự án trên Linux/WSL2. Các lệnh baseline đã có cấu hình:

```bash
cmake -S . -B build -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Kiểm tra bộ nhớ không tương tác, dùng làm smoke test trước bộ ca Mốc 4B. Lưu log mỗi lần chạy vào một thư mục mới; đây chưa thay thế bộ kiểm tra tài nguyên đầy đủ:

```bash
memory_log_dir=$(mktemp -d)
printf 'Log Valgrind: %s\n' "$memory_log_dir"
printf 'pwd\nhelp\nexit\n' | valgrind \
  --leak-check=full --show-leak-kinds=all \
  --errors-for-leak-kinds=definite,indirect,possible \
  --track-fds=yes --trace-children=no --error-exitcode=99 \
  --log-file="$memory_log_dir/valgrind.%p.log" \
  ./build/minishell
```

`--error-exitcode` đánh dấu lỗi Memcheck; cảnh báo descriptor cần được đối chiếu baseline riêng. `--trace-children=no` không theo chương trình ngoài sau `exec`; mã con trước `exec` vẫn cần được xem trong log. Khi tổng hợp CI, kiểm tra mọi log PID thay vì chỉ dựa vào mã thoát shell cha.

Quan sát zombie bằng terminal thứ hai trong lúc phiên test còn chạy; thay `12345` bằng PID Minishell do test runner ghi nhận:

```bash
shell_pid=12345
ps -o pid,ppid,pgid,stat,args --ppid "$shell_pid"
```

Trạng thái `STAT` bắt đầu bằng `Z` là zombie. Lệnh này chỉ xem con trực tiếp hiện tại; test orphan phải giữ danh sách PID/PGID từ trước khi thoát và kiểm tra chúng sau đó. Không dùng việc thiếu kết quả `--ppid` sau khi shell kết thúc làm bằng chứng rằng mọi tác vụ đã được dọn.

Sau khi hoàn thiện Mốc 5:

```bash
make test
make memcheck
docker build -f docker/Dockerfile -t minishell .
docker run --init -it --rm minishell
```

Các test tạo/xóa tệp phải dùng thư mục tạm; test tiến trình chỉ gửi tín hiệu tới tiến trình do chính ca test tạo ra. Test tương tác cần PTY/terminal để kiểm tra đúng tín hiệu và quyền điều khiển terminal.

## 7. Phân công và điều kiện kết thúc

Theo phân công trong báo cáo:

| Phần việc | Phụ trách |
| --- | --- |
| Executor, pipeline, chuyển hướng I/O | Lê Đình Minh Dương |
| Tokenizer/parser, builtin | Đỗ Tùng Lâm |
| Tín hiệu, chạy nền, thu hồi tiến trình con | Thành viên MSSV 20224065 |
| Test memory leak/descriptor, zombie/orphan và cleanup khi thoát | Cả nhóm; phối hợp phần executor và tín hiệu |
| Giao diện terminal, kiểm tra trực quan và cập nhật test prompt | Cả nhóm, phân công bổ sung |
| Thiết kế chung, kiểm thử, Valgrind và báo cáo | Cả nhóm |

Tài liệu ghi tên thành viên MSSV 20224065 chưa thống nhất giữa trang bìa và bảng phân công; slide trang 3 hiện chỉ liệt kê hai thành viên. Cần thống nhất danh sách trước khi bàn giao. Tài liệu không quy định thời hạn cho từng mốc nên kế hoạch dùng thứ tự phụ thuộc, chưa gán ngày hoặc thời lượng.

Đợt hoàn thiện kết thúc khi các yêu cầu bắt buộc có bằng chứng nghiệm thu, giao diện terminal đạt Mốc 4A, bộ kiểm tra memory leak/zombie/orphan đạt Mốc 4B, build/CTest/memcheck đạt trên môi trường đích, Docker và CI hoạt động, demo tái hiện được và tài liệu phản ánh đúng sản phẩm. Chưa đánh dấu hoàn thành chức năng chỉ dựa trên việc có tệp mã nguồn.

Giới hạn khi lập kế hoạch: đã đọc hai tài liệu và đối chiếu mã/cấu hình liên quan; chưa chạy build, CTest, Docker, Valgrind hoặc test vòng đời tiến trình. Các yêu cầu kiểm tra/cleanup mới là kế hoạch, chưa phải xác nhận mã hiện tại không leak/zombie/orphan; SIGKILL và daemon chủ động tách nhóm có giới hạn đã nêu tại Mốc 4B.
