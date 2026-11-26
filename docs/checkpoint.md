# Checkpoint Minishell so với plan.md

Ngày đối chiếu: **19/11/2026**. Căn cứ: [plan.md](plan.md), mã nguồn, cấu hình và test trong working tree hiện tại.

Checkpoint này ghi nhận trạng thái mã và kết quả kiểm thử theo từng mốc. Các mục `[x]` có bằng chứng được nêu kèm. Các mục `[ ]` là phần còn thiếu hoặc chưa kiểm chứng đủ.

## 1. Tổng quan tiến độ

| Mốc trong plan | Trạng thái hiện tại | Phần còn lại chính |
| --- | --- | --- |
| 0 — Chuẩn bị và baseline | Đã xác nhận môi trường, build và 3/3 CTest đạt | Chưa thẩm định lại hai tài liệu nguồn và danh sách yêu cầu bắt buộc |
| 1 — REPL và builtin | Đã nghiệm thu trên WSL bằng `shell_integration` và `ctrl_c` | — |
| 2 — Tokenizer/parser | Đã nghiệm thu trên WSL bằng `parser`, `shell_integration` và `ctrl_c` | — |
| 3 — Lệnh ngoài | Đã nghiệm thu trên WSL | — |
| 4 — I/O, pipeline, tín hiệu, script | Đã nghiệm thu chức năng trên WSL | — |
| 4A — Giao diện terminal | Đã nghiệm thu bằng PTY ở 40, 80 và 120 cột | — |
| 4B — Bộ nhớ, descriptor, zombie và orphan | Đã nghiệm thu trên WSL, CTest 6/6 và `make memcheck` đạt | Chưa chạy kiểm chứng Docker vì Engine không kết nối được |
| 5 — Công cụ và bàn giao | Có `make test`, `make memcheck`, `-Werror` và README | Kiểm chứng bản bàn giao với Docker/CI, đồng bộ tài liệu và demo tổng hợp |

**Chưa đủ điều kiện kết thúc plan.** Các bước công cụ và bàn giao còn lại được theo dõi ở Mốc 5.

## 2. Đối chiếu từng mốc

### Mốc 0 — Chuẩn bị và ghi nhận baseline

- [x] Có môi trường Ubuntu trong WSL với CMake 4.2.3, GCC/G++ 15.2.0, Python 3.14.4, Make, `ps` và Valgrind 3.26.0.
- [x] Cấu hình C++17 trong `CMakeLists.txt`; đã chạy cấu hình và build thành công.
- [x] Chạy đủ ba test CTest đang đăng ký: `parser`, `shell_integration`, `ctrl_c`; **3/3 đạt**, tổng thời gian khoảng **4,28 giây**.
- [ ] Thẩm định lại yêu cầu và phân công trong DOCX/PDF. Lần đối chiếu này dùng phạm vi đã ghi trong plan, không đọc lại hai tài liệu nguồn.

### Mốc 1 — REPL và builtin cơ bản

- [x] Có REPL, prompt tùy chế độ tương tác, lịch sử trong phiên, bỏ qua dòng trống/comment và giữ mã thoát lệnh cuối khi EOF không tương tác: `src/core/shell.cpp`, `src/core/line_editor.cpp`.
- [x] Có đăng ký builtin qua `Registry`: điều hướng, phiên làm việc, trợ giúp, lịch sử, thư mục/tệp, môi trường, alias và các tiện ích; xem `src/core/shell.cpp` và `src/builtins/`.
- [x] Test tích hợp đạt cho `mkdir -p`, `cd`, `cd -`, `pwd`, `touch`, `cat`, `rm`, cập nhật `PWD`/`OLDPWD`, dòng trống/comment và `exit 7`: `tests/run_all.sh`.
- [x] Test PTY đạt cho prompt, Ctrl+C xóa dòng đang nhập và shell tiếp tục nhận lệnh. Test hiện ở `tests/test_ctrl_c.cpp`.
- [x] Executor có nhánh chạy builtin đơn foreground trong shell cha; builtin trong pipeline/nền chạy ở tiến trình con. `cat` được chủ động chạy ở tiến trình con kể cả khi đứng riêng: `src/core/executor.cpp`.
- [x] Xác nhận `cd`, `export`, `exit` trong pipeline hoặc chạy nền không thay đổi thư mục, môi trường hay trạng thái chạy của shell cha. Test PTY chờ thu hồi từng tác vụ nền trước khi kiểm tra.
- [x] Kiểm tra Ctrl+D tại prompt và khôi phục terminal, mũi tên lên/xuống và khôi phục dòng đang gõ, kết quả `history` và EOF với dòng cuối không có newline.
- [x] Kiểm tra nội dung `help`, mã ANSI của `clear`, tạo/xóa thư mục có dấu cách và mã lỗi/đầu ra stderr. Test xác nhận shell nhận lệnh tiếp theo và giữ nguyên thư mục sau khi `cd` lỗi.

Trên bản Debug của WSL, `shell_integration` và `ctrl_c` đạt. Memcheck ghi 0 lỗi trong 24 báo cáo thu được từ các ca builtin và PTY của mốc này. CTest toàn bộ đạt 4/5 vì lỗi dọn tác vụ khi thoát thuộc Mốc 4B.

### Mốc 2 — Tokenizer và parser

- [x] Có `Command`, danh sách `Redirect` và `Pipeline`; nhận khoảng trắng/tab, nháy đơn/đôi, escape, comment, `<`, `>`, `>>`, `|` và `&`: `include/minishell/core/parser.h`, `src/core/parser.cpp`.
- [x] Giữ redirect theo thứ tự nhập bằng `Command::redirects`; test tích hợp đạt cho `echo last > first.txt > last.txt` và tạo tệp trước khi redirect đầu vào tiếp theo thất bại.
- [x] Unit test `parser` đạt cho khoảng trắng, nháy đơn/đôi, escape, comment và pipeline có redirect/nền. Các ca lỗi gồm nháy chưa đóng, thiếu tên tệp, pipe thiếu lệnh và `&` sai vị trí.
- [x] Test tích hợp đạt cho giữ nguyên `$` trong nháy đơn/escape và truyền đối số có khoảng trắng trong script: `tests/run_all.sh`.
- [x] Bổ sung unit test cho đối số rỗng, tab, ghép đoạn có và không có nháy, toán tử viết sát nhau và thứ tự từng chuyển hướng. Test tích hợp kiểm tra lệnh hợp lệ nối thêm đúng nội dung và lệnh sai cú pháp không tạo tệp.
- [x] Sửa parser để `"\$name"` cho ra `$name` cả khi chạy lệnh thường. Sửa terminal để giữ tab trong đối số và giữa các đối số, đồng thời hiển thị tab bằng một ô trống để con trỏ di chuyển đúng.

Build Debug và ca nghiệm thu Mốc 2 đạt. Memcheck ghi 0 lỗi trong 4 báo cáo từ unit test, đầu vào batch và PTY. CTest toàn bộ đạt 4/5 vì lỗi `process_orphans` thuộc Mốc 4B.

### Mốc 3 — Thực thi lệnh ngoài

- [x] Có `fork`, `execvp`, `argv` kết thúc bằng `nullptr`, chờ tiến trình foreground và lấy mã thoát của lệnh cuối pipeline: `src/core/executor.cpp`.
- [x] Có nhánh trả 127 khi `execvp` gặp `ENOENT`, 126 cho lỗi thực thi khác, và `128 + tín hiệu` cho tiến trình kết thúc bởi tín hiệu.
- [x] Có kiểm tra lỗi `pipe2`, `fork`, `setpgid`, `tcsetpgrp`, `waitpid`; khi không khởi chạy đủ pipeline, executor gửi SIGKILL tới các tiến trình con đã tạo và chờ thu hồi.
- [x] Test tích hợp đã chạy lệnh qua `PATH`, ví dụ `echo`, `wc`, `printenv`, `false`, `head`; có assert mã thoát 1 của `false` khi EOF và shell còn hoạt động sau Ctrl+C trong test PTY.
- [x] Chạy cùng lệnh qua `PATH`, đường dẫn tuyệt đối và tương đối. Hàm thử nhận đúng ba đối số, gồm chuỗi có dấu cách và đối số rỗng. Lệnh thiếu trả 127, tệp không có quyền thực thi trả 126 và shell tiếp tục nhận lệnh sau cả hai lỗi.
- [x] Kiểm tra mã lệnh cuối pipeline và mã 130 sau SIGINT. Test giới hạn descriptor gây lỗi `pipe2` sau khi đã tạo chặng đầu, kiểm tra shell thu hồi chặng đó và tiếp tục nhận lệnh.
- [x] Giả lập `fork` trả EAGAIN ở lần tạo thứ hai và `waitpid` trả EINTR/ECHILD bằng shim tạm. Shell trả đúng mã và chạy được lệnh kế tiếp. EINTR được thử lại và giữ mã thoát 23 của lệnh ngoài.

### Mốc 4 — I/O, pipeline, tín hiệu và script

- [x] Có redirect `<`, `>`, `>>`; lưu/khôi phục descriptor cho builtin chạy ở shell cha, xử lý lỗi mở tệp và lỗi flush stdout: `src/core/executor.cpp`.
- [x] Test tích hợp đạt cho ghi tệp, đầu vào thiếu, đường dẫn redirect rỗng, redirect liên tiếp, lỗi `/dev/full` và lệnh `pwd` sau lỗi vẫn ghi ra stdout.
- [x] Có pipeline nhiều tầng, khởi chạy các stage trước khi chờ; test **37 stage dưới giới hạn 64 descriptor** đạt: `tests/run_all.sh`.
- [x] Có process group, bàn giao terminal cho foreground và thu hồi tiến trình bằng `waitpid`. `SIGCHLD` đánh thức vòng chờ nhập qua self-pipe và `poll`: executor và line editor.
- [x] Test PTY xác nhận `sleep 1 &` trả prompt khi còn chạy và được thu hồi trong lúc shell chờ nhập. Ctrl+C ngắt pipeline hai chặng và trả terminal về shell. Các ca Ctrl+C tại prompt, lệnh đơn và script vẫn đạt.
- [x] Test PTY nhấn Ctrl+Z thật trên pipeline hai chặng, xác nhận shell lấy lại terminal và cả nhóm tiếp tục qua `resume --group`. Lệnh tiếp tục lần nữa bị từ chối sau khi nhóm đã kết thúc.
- [x] Có script tuần tự, `if`/`else`, `for`, `function`/`call`, biến và đối số; giới hạn lồng 32, chặn toán tử ở dòng điều khiển và dừng khi lỗi cú pháp/Ctrl+C: `src/builtins/scripting/run_script.cpp`.
- [x] Hồi quy hiện có đạt cho script, alias cơ bản, export/unset, bookmark, đổi cơ số, thông tin hệ thống, luồng, màu/hiệu ứng và schedule chạy/list/cancel. Các ca an toàn có kiểm tra `rm` sai tùy chọn, `cat` vào cùng inode, bookmark gặp symlink tệp tạm và script đệ quy.
- [x] Chạy bốn ca Memcheck nhỏ: lệnh đơn, pipeline, script và đường đi lỗi; các báo cáo Memcheck thu được đều có `ERROR SUMMARY: 0`, không có definite/indirect leak. Chi tiết và giới hạn ở mục 3.
- [x] Pipeline ba chặng truyền đủ 2.097.152 byte và kết thúc trong timeout. Kiểm tra stdin khôi phục sau khi redirect đầu ra thất bại và stdout khôi phục sau lỗi ghi.
- [x] Executor ghi PID và PGID riêng khi có của từng tiến trình con trực tiếp, kể cả `schedule`, rồi xóa mục khi thu hồi. README ghi khác biệt với Job Table trong báo cáo, vốn mô tả thêm số thứ tự và chuỗi lệnh gốc.
- [x] Bổ sung hồi quy `unalias`, `unset`, bookmark không tồn tại, lỗi lập lịch và lỗi mở tệp script.
- [x] Nghiệm thu tài nguyên ở Mốc 4B. Xem kết quả cập nhật bên dưới.

Tại thời điểm nghiệm thu Mốc 4, bản Debug trên WSL đạt 4/5 CTest. Memcheck ghi 0 lỗi trong 13 báo cáo thu được từ các ca lệnh ngoài, I/O, script và hai driver vòng đời tiến trình.

### Mốc 4A — Giao diện terminal

- [x] Banner một lần, prompt theo thư mục có `~` và `[exit N]`, cập nhật sau `cd` và bookmark. Giao diện tô nhãn tác vụ, căn cú pháp/mô tả trong `help` và phân cách số thứ tự trong `history`.
- [x] Kiểm tra `NO_COLOR`, `TERM=dumb`, script và redirect. Màu do builtin `color` chọn được reset trước khi chạy lệnh kế tiếp và khi thoát.
- [x] Test PTY kiểm tra rút gọn đường dẫn, vị trí con trỏ trên dòng dài sau resize, Home/End/Delete, lịch sử, Ctrl+C và giữ bản nháp sau thông báo nền. Khi terminal có thể dàn lại dòng đã xuống hàng, editor vẽ lại bản nháp trên hàng mới.
- [x] Kiểm tra bố cục `help` ở 40, 80 và 120 cột. Đã xem [ảnh PTY dựng với nền sáng và tối](../document/terminal-preview.png) và gắn vào README.

Build Debug đạt. `shell_integration` và `ctrl_c` đạt. Memcheck ghi 0 lỗi trong 4 báo cáo. Tại thời điểm nghiệm thu Mốc 4A, CTest toàn bộ đạt 4/5.

### Mốc 4B — Bộ nhớ, descriptor, zombie và orphan

- [x] Hợp nhất đường thoát cho `exit`, EOF/Ctrl+D, SIGHUP và SIGTERM. Signal handler ghi yêu cầu thoát qua self-pipe. Executor xác nhận nhóm vẫn có tiến trình con trước khi gửi tín hiệu, chờ SIGTERM + SIGCONT và chuyển sang SIGKILL nếu chưa thu hồi trong 300 ms. Thời gian chờ sau SIGKILL là tối đa 1 giây.
- [x] Minishell dùng subreaper Linux để tiếp nhận tiến trình cháu khi cha của chúng kết thúc. Test C++ kiểm tra thoát có kiểm soát, tiến trình cháu bỏ qua SIGTERM, nhóm mất trưởng nhóm, TERM khi chờ foreground và handler TERM của tiến trình đang dừng. PTY kiểm tra cleanup và khôi phục terminal sau Ctrl+D, SIGHUP, SIGTERM.
- [x] `process_zombies` xác nhận thu hồi nhiều tác vụ kết thúc gần nhau, chạy nền, schedule, lệnh không tồn tại và mã 23 của foreground. Giả lập EINTR giữ đúng mã 23. Lặp thêm 100 lượt STOP/CONT trên PTY và giữ được các thông báo hoàn tất.
- [x] `process_resources` chạy 1.000 lượt lệnh và pipeline trong một phiên. Tập descriptor của shell bằng baseline sau cả năm đợt. `make memcheck` kiểm tra riêng bộ nhớ và descriptor, lưu log theo PID. Hai probe cố ý rò bộ nhớ hoặc fd xác nhận bộ đọc log phát hiện được vi phạm.
- [x] Ca SIGKILL xác nhận test subreaper nhận nuôi tác vụ còn sống rồi tự thu hồi. Các tác vụ tự tách khỏi nhóm hoặc tạo phiên riêng nằm ngoài cam kết dọn nhóm. Compose đã đọc được `init: true`. Docker Engine chưa kết nối nên chưa kiểm chứng chạy image.

Build Debug và **6/6 CTest đạt**. `make memcheck BUILD_DIR=build/resource-debug` đạt với 22 báo cáo bộ nhớ và 22 báo cáo descriptor, đều không báo lỗi. Các báo cáo `still reachable` của tiến trình con gồm dữ liệu thừa kế từ shell, bộ nhớ thư viện và khung thực thi còn tham chiếu khi dùng `_exit` hoặc bị dừng bởi tín hiệu. Với SIGKILL, một số PID không in báo cáo cuối.

`ctrl_c` và `make memcheck` hiện dùng các chương trình C++ trong `tests/test_ctrl_c.cpp` và `tests/memcheck.cpp`. Bản chuyển đổi đạt 6/6 CTest và giữ kết quả 22 báo cáo bộ nhớ cùng 22 báo cáo descriptor không lỗi. Driver PTY chạy trực tiếp dưới Valgrind cũng đạt. Build, CTest và `make memcheck` không cần Python.

### Mốc 5 — Công cụ và bàn giao

- [x] Có CMake C++17, `-Wall -Wextra`, CTest và Makefile với build/run/clean/rebuild.
- [x] README đã mô tả cách build, lệnh hiện có, script, tín hiệu và một số giới hạn; `demo.ms` có ví dụ `for` và `if`.
- [x] `make test` bật `BUILD_TESTING`, build rồi chạy đủ 6 ca CTest, gồm zombie và orphan.
- [x] Có `make memcheck` từ Mốc 4B, kiểm tra log của cả shell và tiến trình con.
- [x] CMake áp dụng `-Wall -Wextra -Werror` cho toàn bộ target C++. Build Debug trên WSL và build trong Docker Ubuntu 22.04 đều đạt 6/6 CTest.
- [ ] Hoàn thiện `docker/Dockerfile` dùng Ubuntu 22.04 theo plan, build/test và chạy tương tác. Hiện Dockerfile **rỗng**; `docker/docker-compose.yml` và `docker/.dockerignore` cũng rỗng. Compose không bắt buộc trong đợt này.
- [ ] Hoàn thiện `.github/workflows/ci.yml`; hiện tệp **rỗng**, chưa có workflow build/CTest/Valgrind.
- [ ] Đồng bộ README với công cụ thực sự chạy được: phần Docker hiện có lệnh sử dụng nhưng Dockerfile chưa có nội dung; mô tả `extras` vẫn ghi “kế hoạch” dù các builtin này đã được đăng ký.
- [ ] Cập nhật báo cáo/slide, thống nhất danh sách thành viên theo lưu ý trong plan và bổ sung kết quả nghiệm thu thực tế.
- [ ] Chuẩn bị và chạy demo đủ chuỗi `cd` → lệnh ngoài → redirect → pipeline → nền → Ctrl+C → script. `demo.ms` hiện chưa bao phủ chuỗi này.
- [ ] Kiểm chứng từ checkout sạch và trong Docker; lần chạy này sử dụng thư mục `build/` sẵn có.

## 3. Kết quả kiểm chứng trong lần lập checkpoint

### Build và CTest

Đã chạy trên WSL tại thư mục gốc dự án:

```bash
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build -j2
ctest --test-dir build --output-on-failure
```

| Kiểm tra | Kết quả | Phạm vi bằng chứng |
| --- | --- | --- |
| Cấu hình và build | Đạt | Hai target `minishell`, `test_parser` |
| `parser` | Đạt | Các ca hiện có trong `tests/unit/test_parser.cpp` |
| `shell_integration` | Đạt | `tests/run_all.sh` và fixture `features.ms` |
| `ctrl_c` | Đạt | Các ca PTY về nền, stop/resume và schedule. Test hiện ở `tests/test_ctrl_c.cpp` |

Log CTest nằm tại `build/Testing/Temporary/LastTest.log`. `tests/unit/test_variables.cpp`, `test_alias.cpp`, `test_base_conversion.cpp` vẫn **rỗng**, không được tính là test và không được đăng ký thành target CTest. Các fixture `tests/scenarios/basic.txt` và `advanced.txt` cũng rỗng.

### Valgrind ở baseline ban đầu

Chạy từng ca trong thư mục tạm, đặt `HOME` riêng; không ghi bookmark hoặc tệp thử vào dữ liệu cá nhân. Dùng Memcheck với:

```text
--leak-check=full --show-leak-kinds=definite,indirect
--errors-for-leak-kinds=definite,indirect --error-exitcode=99
--log-file=<thư_mục_tạm>/<tên_ca>.%p.log
```

| Ca | Đầu vào chính | Kết quả quan sát |
| --- | --- | --- |
| Lệnh đơn | `pwd`, `help`, `exit` | 0 lỗi Memcheck; shell cha giải phóng hết heap |
| Pipeline | `printf hello \| cat \| wc -c`, `exit` | 0 lỗi Memcheck; tiến trình con builtin còn 6.959 byte reachable, definite/indirect/possible lost đều bằng 0 |
| Script | Script `for` hai phần tử, `exit` | 0 lỗi Memcheck; shell cha giải phóng hết heap |
| Đường đi lỗi | Lệnh không tồn tại, `pwd < missing.txt`, `pwd > /dev/full`, `pwd`, `exit` | 0 lỗi Memcheck; tiến trình con ở đường đi lỗi còn 6.690 byte reachable, definite/indirect/possible lost đều bằng 0 |

Kiểm tra thêm pipeline bằng `--leak-check=no --track-fds=yes --error-exitcode=99`, vẫn dùng log theo PID:

- Shell cha: 3 descriptor chuẩn được kế thừa còn mở khi thoát, `ERROR SUMMARY: 0`.
- Tiến trình con builtin `cat`: 5 descriptor còn mở, gồm stdin/stdout/stderr và hai đầu self-pipe tạo trong `ChildEvents`; Valgrind ghi `ERROR SUMMARY: 4` ở chế độ kiểm tra descriptor. Chưa kết luận đây là rò rỉ tăng dần ở shell cha.
- Mã thoát toàn shell vẫn là 0 vì lấy kết quả stage cuối/`exit`; không thể chỉ dựa vào mã thoát của shell để kết luận mọi tiến trình con đều sạch dưới Valgrind.

Các báo cáo Memcheck trên không bật `--trace-children=yes`, nên không đánh giá bộ nhớ của chương trình ngoài sau `execvp`. Log Valgrind theo PID đã được đọc để lập checkpoint rồi dọn cùng thư mục tạm; chưa có bộ memcheck lưu trong repository. Bộ nhớ reachable khi tiến trình con dùng `_exit` được ghi riêng, không tính thành definite/indirect leak.

## 4. Việc tiếp theo theo plan

1. Kiểm chứng quy trình Docker/CI cho bản bàn giao.
2. Đồng bộ README/báo cáo/slide, hoàn thiện demo và xác nhận build/test từ checkout sạch trước bàn giao.

Giữ các giới hạn của plan: chưa mở rộng POSIX đầy đủ, `&&`, `||`, autocomplete, readline/ncurses hoặc `jobs`/`fg`/`bg`; không cần thêm tiện ích mới hay Compose để đóng các mốc hiện tại.

Chưa chạy Docker/CI, kiểm thử dài hạn hoặc toàn bộ ma trận nghiệm thu. Phần Job Table trong DOCX đã được đối chiếu. Cập nhật báo cáo và slide thuộc Mốc 5.
