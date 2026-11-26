# Review mã nguồn Minishell

Minishell là shell C++17 cho đồ án Hệ điều hành. Người dùng nhập lệnh qua terminal hoặc stdin, parser tạo pipeline, rồi executor chạy builtin hoặc gọi chương trình ngoài. Phạm vi đánh giá là một người dùng trên Linux/WSL, gồm demo tương tác, script ngắn, pipeline và vài tiến trình nền.

**Mốc rà soát** · Nhánh `test2`, commit `c24028a`, ngày 19/11/2026. Báo cáo đối chiếu mã C++, header, test, mẫu, CMake, Makefile, Docker, CI và README với phạm vi trong [plan.md](plan.md) và các lần kiểm tra trong [checkpoint.md](checkpoint.md).

## Cập nhật sau khi sửa

- **Mục 1, 13–14.** Đã thêm Dockerfile, Compose, `.dockerignore` ở gốc và workflow Linux chạy build/CTest. `make -n -j2 rebuild` cho thấy bước dọn chạy trước build. CMake giữ `CMAKE_INSTALL_PREFIX` do người dùng chỉ định. Đã bỏ tám tệp mẫu và test rỗng.
- **Mục 2–9, 11–12.** Đã xử lý nhập UTF-8, Ctrl+C sau Esc, stdin đóng, khôi phục terminal khi nhận SIGTERM/SIGHUP và tiếp tục nhóm bằng `resume --group PGID`. Đã sửa bookmark tương đối, kiểm tra cấu trúc script và tách mã 130 khỏi SIGINT, kiểm tra đối số, từ chối alias ngoài phạm vi hỗ trợ và đọc CRLF. Test kiểm tra đúng dòng kết quả pipeline, xác nhận `dance` dừng khi bị ngắt và kiểm tra mã thoát shell. README ghi rõ cách gộp `"$@"`.
- **Mục 10.** Valgrind xác nhận tiến trình con builtin chỉ còn ba descriptor chuẩn khi thoát. Số descriptor của shell cha giữ ở 5 qua 50 pipeline.
- **Kiểm chứng trên WSL.** Build Release với `-Werror` và `-D_GLIBCXX_ASSERTIONS` thành công. CTest đạt 3/3. Giả lập `pthread_create` trả EAGAIN ở lần tạo thứ hai xác nhận shell chờ luồng đã tạo và nhận được lệnh kế tiếp.
- **Còn chờ kiểm chứng.** Compose đọc được cấu hình. Docker Engine trên máy chưa kết nối được nên chưa build/chạy image. Workflow chưa chạy trên GitHub Actions.

## Việc cần làm sau review ngày 20/11/2026

Checklist này áp dụng cho nhánh `test2` tại commit `8808e2e`. Bản Debug trên WSL build với `-Werror` và đạt 6/6 CTest. Valgrind smoke test cùng hai driver zombie và orphan đều trả mã 0. Các log có tổng kết ghi nhận 0 lỗi. Các phát hiện bên dưới cần kiểm tra riêng vì bộ test hiện tại chưa bao phủ các tình huống đó.

### Ưu tiên sửa

- [x] **P2 — Ctrl+C khi stdin chuyển hướng.** Chuyển SIGINT tới nhóm foreground khi shell có terminal nhưng không bàn giao terminal cho nhóm. Ca PTY đạt khi Ctrl+C ngắt `sleep` và shell chạy được dòng kế tiếp ngay cả khi stdin đến từ tệp hoặc pipe. [executor.cpp](../src/core/executor.cpp#L308) · [test_ctrl_c.cpp](../tests/test_ctrl_c.cpp)
- [x] **P2 — SIGPIPE khi đầu đọc stdout đóng.** Xử lý lỗi ghi trong shell cha để vẫn chạy bước dọn tác vụ khi thoát. Giữ hành vi SIGPIPE mặc định ở tiến trình con. Ca hồi quy đạt khi đầu đọc đóng sớm, shell thoát và tác vụ nền đã ghi nhận được thu hồi. [shell.cpp](../src/core/shell.cpp#L67) · [bước dọn tác vụ](../src/core/shell.cpp#L156)
- [x] **P2 — Hủy lịch đang dừng.** Giữ tác vụ trong danh sách tới khi `waitpid` xác nhận đã kết thúc. Với tác vụ đang dừng, cho phép nó xử lý SIGTERM sau khi tiếp tục. Ca `stop PID` rồi `schedule cancel PID` đạt khi tác vụ mặc định được thu hồi và biến mất khỏi danh sách sau đó. [scheduler.cpp](../src/builtins/scripting/scheduler.cpp#L45)
- [x] **P2 — `run_script` chờ đọc FIFO.** Nếu script chỉ nhận tệp thường, mở và kiểm tra loại tệp theo cách tránh chặn trên FIFO. Nếu giữ hỗ trợ FIFO, cài xử lý Ctrl+C trước bước mở/đọc và truyền trạng thái ngắt ra ngoài. Ca thử đạt khi shell từ chối sớm hoặc trở lại nhận lệnh sau Ctrl+C dù đầu ghi vẫn mở. [run_script.cpp](../src/builtins/scripting/run_script.cpp#L474)

### Hoàn thiện kiểm thử và tài liệu

- [x] **P3 — Báo đúng vị trí lỗi trong script.** Giữ tên tệp và số dòng nguồn của thân hàm. Ca lỗi ở dòng 4 bên trong hàm phải hiện tên tệp và dòng 4. [run_script.cpp](../src/builtins/scripting/run_script.cpp#L422)
- [x] **P3 — Kiểm tra orphan trước khi bộ test dọn.** Sau khi shell thoát có kiểm soát, kiểm tra cả những tiến trình con mà bộ test nhận nuôi trong lúc shutdown. Giữ ca SIGKILL riêng vì ca này chủ động kiểm tra việc nhận nuôi. [test_processes.cpp](../tests/test_processes.cpp#L270)
- [x] **P3 — Đồng bộ README với mức CMake 3.16.** Dùng `(cd build && ctest --output-on-failure)` và cập nhật các ví dụ chạy lọc test tương ứng. [README.md](../README.md#L116) · [Ghi chú phát hành CMake 3.20](https://cmake.org/cmake/help/v3.20/release/3.20.html#ctest)
- [x] **Kiểm chứng Docker và CI.** Compose đã đọc được cấu hình. Khi Docker Engine hoạt động, build image theo README, xác nhận pipeline mẫu in `5` và mở được phiên tương tác. Kiểm tra workflow build và CTest trên GitHub Actions khi có lượt chạy. [README.md](../README.md#L186) · [ci.yml](../.github/workflows/ci.yml)

Sau khi sửa mã, chạy build Debug, toàn bộ CTest và Valgrind Memcheck với ca vừa sửa. Nếu thay đổi vòng đời tiến trình, chạy cả `process_zombies` lẫn `process_orphans` bằng CTest và Valgrind theo [minishell-debug](../.agents/skills/minishell-debug/SKILL.md).

**Kiểm chứng bản sửa.** Build Debug với `-Werror` và build theo lệnh CI trên WSL đều đạt 6/6 CTest. `make memcheck BUILD_DIR=build/review-fixes` đạt cả smoke, zombie và orphan. Các báo cáo hoàn tất ghi nhận 0 lỗi bộ nhớ và descriptor. Valgrind trên bộ PTY và ca script FIFO/lỗi dòng 4 cũng ghi nhận 0 lỗi.

**Docker.** Build image `minishell` trên Ubuntu 22.04 đạt 6/6 CTest. Pipeline mẫu in đúng `5`. Phiên `docker run --init -it --rm minishell` nhận lệnh và trả mã `7` cho `exit 7`. Compose đọc được service `minishell`.

**GitHub Actions.** Build và CTest đều đạt ở commit `8808e2e` trên nhánh `test2`. Kết quả cho bản sửa hiện tại là từ build và CTest trên WSL. [Lượt chạy GitHub Actions](https://github.com/ldmduong/Minishell/actions/runs/44543451324)

## Kết quả kiểm chứng tại commit `c24028a`

Phần từ đây ghi lại lần review ngày 19/11/2026. Xem checklist phía trên để theo dõi các việc còn lại ở bản `8808e2e`.

| Phép kiểm tra | Kết quả |
| --- | --- |
| Build Release mới trên WSL với GCC 15.2, `-Werror` và `-D_GLIBCXX_ASSERTIONS` | Thành công |
| CTest | **3/3 đạt** trong 4,15 giây. Gồm `parser`, `shell_integration` và `ctrl_c` |
| Pipeline truyền 2 MiB qua ba chặng | Đếm đúng 2.097.152 byte |
| Terminal giả (PTY) | Xác nhận lỗi với văn bản tiếng Việt, phím Esc, và việc tiếp tục pipeline sau Ctrl+Z |
| Valgrind, một lần chạy pipeline có builtin `cat` | Đầu ra đúng. Log ở tiến trình con ghi nhận hai đầu pipe nội bộ còn mở |
| Docker Compose | Lệnh `docker compose -f docker/docker-compose.yml config --services` trả `empty compose file` |

Các mục ghi **đọc mã** được suy ra từ đoạn triển khai và cần ca kiểm thử riêng trước khi sửa. Các phép thử ghi tệp dùng thư mục tạm.

## Cần sửa trước

### 1. Docker được hướng dẫn trong README nhưng chưa có cấu hình — P1

- **Hiện trạng.** README có lệnh build và chạy, trong khi `Dockerfile`, `docker-compose.yml` và `docker/.dockerignore` đều rỗng. Compose báo lỗi ngay ở bước đọc cấu hình. [README](../README.md#L151) · [Dockerfile](../docker/Dockerfile) · [Compose](../docker/docker-compose.yml)
- **Sửa gọn.** Hoàn thiện một Dockerfile dùng CMake, đặt `.dockerignore` ở thư mục gốc nếu context là `.` và cho Compose trỏ tới đúng Dockerfile. Kiểm tra image bằng một pipeline có đầu ra xác định rồi thử phiên tương tác.
- **Ảnh hưởng.** Máy khác chưa thể làm theo hướng dẫn Docker để chạy đồ án.

### 2. Terminal thay đổi nội dung người dùng gõ và có thể nuốt Ctrl+C — P1

- **Hiện trạng.** Line editor chỉ nhận byte ASCII. Gõ `echo "tiếng Việt"` trong PTY cho ra `ting Vit`. Khi nhận Esc, editor đọc thêm một byte và bỏ qua nếu byte đó không mở chuỗi phím đặc biệt. Ca gõ lệnh, nhấn Esc rồi Ctrl+C vẫn có thể chạy lệnh khi nhấn Enter. [line_editor.cpp](../src/core/line_editor.cpp#L190)
- **Sửa gọn.** Đưa phím theo sau Esc về luồng xử lý thông thường nếu nó không thuộc chuỗi đặc biệt. Sau đó xử lý UTF-8 theo ký tự khi di chuyển và xóa. Nếu đồ án chỉ hỗ trợ ASCII, báo rõ khi dòng có ký tự chưa hỗ trợ và hủy dòng đó.
- **Ảnh hưởng.** Tên tệp tiếng Việt có thể thành tên khác. Người dùng cũng có thể tưởng đã hủy một lệnh trong khi lệnh vẫn nằm ở prompt.

### 3. Đóng stdin trước khi khởi động có thể làm shell chờ mãi — P2

- **Hiện trạng.** Khi fd 0 đã đóng, pipe thông báo tiến trình con có thể lấy chính fd 0. Vòng chờ dùng fd đó cho cả stdin lẫn pipe thông báo. Chạy shell với stdin đóng đã hết thời gian chờ trong ca thử. [line_editor.cpp](../src/core/line_editor.cpp#L31) · [vòng chờ đọc](../src/core/line_editor.cpp#L99)
- **Sửa gọn.** Phát hiện stdin đóng trước khi tạo pipe nội bộ và kết thúc phiên theo cách nhất quán với EOF hoặc lỗi nhập. Thêm một ca batch có giới hạn thời gian để kiểm tra.
- **Ảnh hưởng.** Trình gọi shell với fd 0 đóng có thể bị kẹt dù không có lệnh nào để chạy.

### 4. Pipeline dừng bằng Ctrl+Z nhưng thông báo chỉ cho biết một PID — P2

- **Hiện trạng.** Executor dừng cả nhóm foreground rồi in PID của một chặng. `resume PID` gửi tín hiệu cho từng tiến trình. Trong PTY, sau khi dừng pipeline hai chặng rồi tiếp tục PID đã in, chặng còn lại vẫn ở trạng thái `T` (stopped). [executor.cpp](../src/core/executor.cpp#L102) · [process.cpp](../src/builtins/system/process.cpp#L145)
- **Sửa gọn.** Ghi rõ mã nhóm tiến trình khi dừng pipeline và hỗ trợ tiếp tục **nhóm job do shell tạo** nếu cần thao tác ngay trong minishell. Làm ca PTY với hai chặng để xác nhận cả nhóm tiếp tục và được thu hồi. Giải pháp này có thể dùng lại cấu trúc nhóm hiện tại.
- **Ảnh hưởng.** Khi demo Ctrl+Z với pipeline, việc tiếp tục một chặng có thể để chặng khác dừng hoặc làm cả pipeline chờ nhau.

### 5. SIGTERM lúc đang nhập có thể để terminal mất echo — P2

- **Hiện trạng.** Line editor tắt `ECHO` và `ICANON` khi đọc từng phím, rồi khôi phục qua destructor khi thoát bình thường. Ca PTY gửi SIGTERM tại prompt cho thấy hai cờ vẫn tắt sau khi minishell thoát. [line_editor.cpp](../src/core/line_editor.cpp#L65)
- **Sửa gọn.** Đưa yêu cầu thoát do SIGTERM và SIGHUP về vòng đọc hiện có để thoát qua nhánh khôi phục terminal. Thêm ca PTY đọc lại cờ terminal sau khi shell dừng.
- **Ảnh hưởng.** Terminal cha có thể không hiện ký tự người dùng gõ sau khi minishell bị kết thúc.

### 6. Bookmark tương đối có thể đưa người dùng vào sai thư mục — P2

- **Hiện trạng.** Bookmark lưu nguyên đối số đường dẫn. Tôi thử lưu `sub` khi đang ở `a`, sang `b` rồi gọi bookmark. Kết quả vào `b/sub` dù bookmark được tạo ở `a`. Ngoài ra, đọc mã cho thấy `HOME` rỗng làm đường dẫn lưu trỏ về thư mục gốc. [bookmark.cpp](../src/builtins/extras/bookmark.cpp#L21) · [nhánh thêm](../src/builtins/extras/bookmark.cpp#L146) · [nhánh mở](../src/builtins/extras/bookmark.cpp#L193)
- **Sửa gọn.** Gắn thư mục hiện tại vào đường dẫn tương đối trước khi lưu mục mới, giữ khả năng đọc mục cũ và từ chối `HOME` rỗng.
- **Ảnh hưởng.** Lệnh kế tiếp có thể thao tác trên tệp trong thư mục khác với nơi người dùng mong đợi.

### 7. Script có thể bỏ qua lỗi cấu trúc hoặc tự dừng vì mã thoát 130 — P2

- **Hiện trạng.** Một `for` thiếu `endfor` trong nhánh `if` sai điều kiện vẫn cho script kết thúc với mã 0. `else extra` và `endif trailing` cũng được chấp nhận. Ngoài ra, chương trình con gọi `exit 130` làm minishell dừng cả script dù không có tín hiệu Ctrl+C. [dò khối](../src/builtins/scripting/run_script.cpp#L128) · [điều kiện dừng](../src/builtins/scripting/run_script.cpp#L285)
- **Sửa gọn.** Kiểm tra thứ tự mở và đóng khối bằng một stack, kể cả nhánh không chạy. Kiểm tra số đối số của từ khóa đóng. Dừng vì ngắt dựa trên tín hiệu thực hoặc cờ ngắt đã có, tách khỏi mã thoát thông thường.
- **Ảnh hưởng.** Lỗi viết script có thể ẩn tới khi điều kiện đổi. Một lệnh ngoài dùng mã 130 cũng có thể làm các dòng sau bị bỏ qua.

### 8. `exit` và `threads demo` chấp nhận đối số sai — P2

- **Hiện trạng.** `exit 7xyz` làm shell thoát với mã 7. `threads demo 1bad` chạy thành công với một luồng. Cả hai chỉ đọc phần đầu là số. Đọc mã cũng cho thấy lỗi tạo luồng có thể thoát khỏi hàm và làm dừng cả shell nếu hệ thống đã cạn tài nguyên. [session.cpp](../src/builtins/core/session.cpp#L13) · [threads.cpp](../src/builtins/system/threads.cpp#L67)
- **Sửa gọn.** Kiểm tra đúng số đối số và toàn bộ chuỗi số. Bắt lỗi tạo luồng, chờ những luồng đã tạo xong rồi trả lỗi cho người dùng.
- **Ảnh hưởng.** Gõ nhầm có thể làm mất phiên tương tác. Khi tài nguyên bị giới hạn, lỗi của một lệnh demo có thể dừng toàn bộ chương trình.

## Nên sửa tiếp

### 9. Hai ca kiểm thử có thể đạt dù chức năng sai — P2

- **Hiện trạng.** Test pipeline tìm chuỗi `12` trong toàn bộ stdout, gồm cả danh sách PID do `procs` in. Test Ctrl+C của `dance` có thể đọc nhầm prompt do editor vẽ lại lúc gõ, và timeout 3 giây dài hơn thời gian chạy tự nhiên khoảng 2,4 giây. Test PTY cũng bỏ qua mã thoát cuối của shell. **Đọc mã tại mốc rà soát.** `tests/run_all.sh:52` và `tests/test_ctrl_c.py:70,124`. Bản test PTY hiện ở [test_ctrl_c.cpp](../tests/test_ctrl_c.cpp).
- **Sửa gọn.** Kiểm tra đúng dòng kết quả của pipeline. Chờ frame đầu tiên của `dance` rồi mới gửi Ctrl+C và đợi prompt mới. Giới hạn thời gian chờ thoát, kiểm tra mã thoát và dọn đúng nhóm tiến trình do test tạo.
- **Ảnh hưởng.** CTest có thể báo xanh dù pipeline hoặc xử lý tín hiệu bị lỗi.

### 10. Hai đầu pipe nội bộ còn mở trong tiến trình con chạy builtin — P3

- **Hiện trạng.** Valgrind ghi nhận thêm fd 3 và 4 trong tiến trình con chạy `cat`. Pipe thông báo dùng `O_CLOEXEC`, nên được đóng khi chạy `execvp` thành công. Builtin chạy trực tiếp rồi `_exit`, vì vậy giữ hai fd cho tới khi kết thúc. [line_editor.cpp](../src/core/line_editor.cpp#L29) · [executor.cpp](../src/core/executor.cpp#L198)
- **Sửa gọn.** Cho nhánh tiến trình con đóng hai đầu pipe nội bộ ngay sau `fork`, qua chỗ quản lý pipe hiện có. Kiểm tra cả con chạy builtin và số descriptor của cha sau nhiều pipeline.
- **Ảnh hưởng.** Mỗi builtin chạy trong pipeline giữ hai fd không dùng. Kết quả hiện tại chưa cho thấy số fd của shell cha tăng dần.

### 11. Alias và đối số script có hành vi dễ hiểu nhầm — P3

- **Hiện trạng.** Đăng ký `alias foo='echo x | wc -c'` báo thành công, nhưng gọi `foo` lại đi tìm lệnh ngoài. Trong script, `"$@"` gộp các đối số thành một chuỗi. Một ca gồm đối số có khoảng trắng, đối số rỗng và đối số cuối chỉ cho ra một đối số. [alias.cpp](../src/builtins/core/alias.cpp#L36) · [shell.cpp](../src/core/shell.cpp#L81) · [run_script.cpp](../src/builtins/scripting/run_script.cpp#L68)
- **Sửa gọn.** Kiểm tra alias khi khai báo và từ chối cú pháp ngoài tập hỗ trợ. Với `"$@"`, ghi rõ quy tắc gộp trong README hoặc giữ từng đối số riêng nếu yêu cầu tương thích shell.
- **Ảnh hưởng.** Lỗi alias chỉ xuất hiện khi sử dụng. Script truyền tiếp tham số có thể mất ranh giới giữa các đối số.

### 12. Tệp CRLF từ Windows có thể làm tên lệnh sai — P3

- **Hiện trạng.** Ca stdin chứa `pwd\r\n` trả mã 127 vì ký tự `\r` còn ở cuối tên lệnh. Đường đọc tệp `.ms` dùng `getline`, nên cùng kiểu xuống dòng cũng để lại `\r`. [line_editor.cpp](../src/core/line_editor.cpp#L241) · [run_script.cpp](../src/builtins/scripting/run_script.cpp#L425)
- **Sửa gọn.** Bỏ đúng một ký tự `\r` cuối dòng ở nguồn nhập batch và tệp script. Thêm một ca CRLF cho mỗi đường vào.
- **Ảnh hưởng.** Tệp soạn trên Windows có thể chạy lỗi trên WSL hoặc Docker dù nội dung nhìn đúng trong editor.

### 13. Lệnh rebuild song song và đường dẫn cài đặt chưa ổn định — P3

- **Hiện trạng.** `rebuild: clean all` cho phép Make chạy dọn và build đồng thời với `-j`. CMake dùng `FORCE` cho `CMAKE_INSTALL_PREFIX`, ghi đè cả đường dẫn do người dùng chọn lúc cấu hình. **Đọc mã.** [Makefile](../Makefile#L18) · [CMakeLists.txt](../CMakeLists.txt#L6)
- **Sửa gọn.** Cho `rebuild` phụ thuộc `clean` rồi gọi `$(MAKE) all` trong recipe. Chỉ đặt đường dẫn cài của dự án khi CMake đang dùng mặc định.
- **Ảnh hưởng.** Build có thể lỗi do tệp bị xóa giữa chừng. Bản cài cũng có thể xuất hiện sai nơi người dùng yêu cầu.

## Có thể dọn sau

### 14. CI và một số tệp đang là chỗ giữ chỗ — P3

- **Hiện trạng.** Workflow CI là 0 byte. Ba unit test, hai fixture và ba chương trình mẫu cũng trống. CTest hiện đăng ký ba ca thực thi. [CI](../.github/workflows/ci.yml) · [CMake](../CMakeLists.txt#L15) · [tests](../tests/) · [samples](../samples/)
- **Sửa gọn.** Khi làm CI, bắt đầu bằng build và CTest. Giữ các ca hồi quy trong bộ test đang chạy và bỏ tám tệp test, fixture, mẫu rỗng nếu chúng không thuộc yêu cầu bàn giao.
- **Ảnh hưởng.** Các tệp trống làm khó phân biệt chức năng đã kiểm tra với phần dự kiến. Dọn chúng giảm tám tệp cần đọc mà không làm mất test đang chạy.

## Kết luận

Giữ luồng `Shell → Parser → Executor → builtin hoặc execvp` để dễ đọc và bảo vệ. Ưu tiên sửa việc terminal nuốt ký tự và Ctrl+C, thêm ca PTY đúng kết quả, rồi hoàn thiện Docker để người khác chạy được. Nếu mục tiêu trước mắt là gửi bản demo sang máy khác, Docker là điều kiện bàn giao trực tiếp.

**Chưa kiểm chứng** · Docker Engine trên máy không kết nối được, nên chưa build hoặc chạy image. Phép Valgrind chỉ bao phủ một pipeline ngắn. Chưa chạy tải dài hạn, mô phỏng cạn tài nguyên tạo luồng, hoặc đọc trực tiếp DOCX/PDF của đồ án.
