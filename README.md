# 🐚 minishell

![C++17](https://img.shields.io/badge/C%2B%2B-17-blue?logo=cplusplus)
![CMake](https://img.shields.io/badge/CMake-%E2%89%A5%203.16-064F8C?logo=cmake)
![Platform](https://img.shields.io/badge/Platform-Linux%20%7C%20WSL-orange?logo=linux)
![Course](https://img.shields.io/badge/Môn-ET4291%20Hệ%20điều%20hành-green)

Một **shell mini** viết bằng C++17 cho môn **Hệ điều hành (ET4291)**. Shell hỗ trợ chạy lệnh ngoài, pipe, chuyển hướng, chạy nền, lịch sử lệnh có mũi tên, cùng nhiều lệnh tích hợp về tệp, tiến trình, luồng và hệ thống.

---

## ✨ Tính năng nổi bật

- **Chạy lệnh ngoài** qua `fork` + `execvp`, ví dụ `ls`, `grep`, `echo`.
- **Pipe** nhiều tầng: `cat file.txt | grep abc | wc -l`.
- **Chuyển hướng** đầu vào và đầu ra: `<`, `>`, `>>`. Các chuyển hướng được áp dụng từ trái sang phải.
- **Chạy nền** với `&`, tự thu hồi tiến trình đã xong ngay cả khi chờ nhập lệnh.
- **Dòng lệnh tương tác**: mũi tên ↑ ↓ để xem lịch sử, ← → để di chuyển con trỏ, `Delete`, `Home`, `End`; `Ctrl+C` hủy dòng đang gõ hoặc dừng lệnh hiện tại, `Ctrl+D` để thoát.
- **Alias** tùy biến: `alias ll='ls -l'`.
- **Biến môi trường**: `env`, `export`, `unset`.
- **Quản lý tiến trình**: xem danh sách, gửi tín hiệu, tạm dừng và tiếp tục.
- **Xem luồng** của một tiến trình và **chạy thử luồng** với `std::thread`.
- **Script**: chạy tệp lệnh, vòng lặp `for`, điều kiện `if` và hàm.
- **Lập lịch** lệnh ngoài chạy trễ, liệt kê và hủy lịch.
- **Tiện ích**: đổi cơ số, lưu bookmark thư mục, màu chữ và hiệu ứng terminal.

---

## 🧭 Danh sách lệnh tích hợp

Gõ `help` để xem danh sách đầy đủ theo nhóm.

| Nhóm | Lệnh | Mô tả |
|---|---|---|
| **Điều hướng** | `cd [-]`, `pwd` | Đổi thư mục, `cd -` quay lại thư mục trước |
| **Phiên làm việc** | `exit [mã]`, `clear`, `help`, `history` | Thoát, xóa màn hình, trợ giúp, xem lịch sử |
| **Thư mục & tệp** | `mkdir [-p]`, `rmdir`, `touch`, `rm [-f] [--]`, `cat` | Quản lý thư mục và tệp. Dùng `rm -- TÊN` nếu tên bắt đầu bằng `-` |
| **Môi trường & alias** | `env`, `export`, `unset`, `alias`, `unalias` | Biến môi trường và bí danh lệnh |
| **Hệ thống** | `ram`, `cpu`, `uptime` | Thông tin RAM, CPU, thời gian hoạt động |
| **Tiến trình & luồng** | `procs`, `kill [-SIG] PID`, `stop PID`, `resume PID`, `resume --group PGID`, `threads PID`, `threads demo N` | Quản lý tiến trình và luồng |
| **Script** | `run_script TỆP [ĐỐI_SỐ]...` | Chạy script có `if`, `for`, `function` và `call` |
| **Lập lịch** | `schedule GIÂY LỆNH`, `schedule list`, `schedule cancel PID` | Chạy trễ lệnh ngoài |
| **Tiện ích** | `base`, `bookmark`, `color`, `dance` | Đổi cơ số, lưu thư mục, màu và hiệu ứng |

---

## 🎬 Thử nhanh

`minishell` hiển thị thư mục hiện tại ở prompt, rút gọn thư mục home thành
`~` và thêm `[exit N]` sau lệnh lỗi. Dùng `NO_COLOR=1 ./build/minishell`
để tắt màu tự động. Với `TERM=dumb`, shell dùng prompt chữ thuần và để
terminal xử lý việc nhập dòng. `color reset` trả màu chữ về mặc định.

![Đầu ra PTY của Minishell ở 40, 80 và 120 cột trên hai bảng màu](document/terminal-preview.png)

```text
minishell ~ $ mkdir -p demo/sub
minishell ~ $ cd demo
minishell ~/demo $ touch a.txt
minishell ~/demo $ echo "xin chào" > a.txt
minishell ~/demo $ cat a.txt | wc -c
minishell ~/demo $ ram
minishell ~/demo $ threads demo 3
minishell ~/demo $ alias ll='ls -l'
minishell ~/demo $ base FF 16 2
minishell ~/demo $ bookmark add project
minishell ~/demo $ schedule 5 echo "chạy sau 5 giây"
minishell ~/demo $ history
minishell ~/demo $ exit
```

Alias hỗ trợ một lệnh cùng các đối số của nó. Đặt pipe, chuyển hướng hoặc
`&` ở dòng gọi alias. Khi Ctrl+Z dừng pipeline, dùng `resume --group PGID`
với PGID shell in ra để tiếp tục cả nhóm ở nền.

### Script

Tạo tệp `demo.ms`:

```text
function greet
  echo "Xin chào $1"
endfunction

for item in mot hai ba
  echo "Mục: $item"
endfor

if 2 -gt 1
  call greet minishell
else
  echo "Điều kiện sai"
endif
```

Chạy tệp thường bằng `run_script demo.ms`. Script hỗ trợ so sánh `==`, `!=`, `-eq`,
`-ne`, `-gt`, `-ge`, `-lt`, `-le` và kiểm tra tệp `-e`, `-f`, `-d`.
Biến môi trường và đối số `$1`, `$2`, `$@` có thể dùng trong script.
`"$@"` ghép các đối số bằng dấu cách thành một đối số duy nhất.
Nháy đơn và dấu `$` có `\` phía trước giữ nguyên giá trị. Các dòng điều khiển
như `if`, `for` và `call` báo lỗi nếu có pipe, chuyển hướng hoặc chạy nền.
Script dừng khi gặp lỗi cú pháp hoặc khi nhấn Ctrl+C. Có thể gọi `run_script`
từ script khác, tối đa 32 tệp đang chạy lồng nhau.

`schedule` chỉ chạy **lệnh ngoài**, không chạy builtin, pipeline hoặc nền; ví dụ:
`schedule 5 echo xong`, `schedule list`, `schedule cancel PID`.
Bookmark được lưu trong `~/.minishell_bookmarks`. Đường dẫn tương đối của
bookmark mới được tính từ thư mục đang đứng lúc thêm.

---

## 🛠️ Yêu cầu

- Linux hoặc **WSL2 Ubuntu** (khuyến nghị Ubuntu 24.04)
- `g++` hỗ trợ C++17
- `cmake` ≥ 3.16
- `make`, `procps`, `gdb` (tùy chọn), `valgrind` (để chạy `make memcheck`)

Cài đặt nhanh trên Ubuntu:

```bash
sudo apt update
sudo apt install -y build-essential cmake gdb valgrind procps git
```

---

## 🚀 Build và chạy

Dùng Makefile (đơn giản nhất):

```bash
make            # cấu hình và build bằng CMake
make run        # build rồi chạy minishell
make test       # build và chạy toàn bộ CTest
make clean      # xóa thư mục build/ và install/
make rebuild    # làm sạch rồi build lại
```

Hoặc dùng CMake trực tiếp:

```bash
cmake -S . -B build
cmake --build build -j
./build/minishell
```

Khi đọc lệnh từ pipe hoặc tệp, minishell bỏ prompt và trả mã thoát của lệnh
cuối khi hết đầu vào. Lệnh `exit MÃ` dùng mã được chỉ định.

Nếu build bằng CMake trực tiếp, chạy kiểm thử trong thư mục build:

```bash
(cd build && ctest --output-on-failure)
```

Ca `ctrl_c` dùng chương trình C++ `test_ctrl_c` để kiểm tra tín hiệu, tác vụ
và giao diện trên PTY. Có thể chạy riêng bằng
`(cd build && ctest -R '^ctrl_c$' --output-on-failure)`.

Các ca C++ về tiến trình đọc `/proc` trên Linux/WSL. Chạy riêng bằng
`(cd build && ctest -R '^process_' --output-on-failure)`.
`process_zombies` kiểm tra thu hồi khi shell chờ nhập và chờ foreground.
`process_orphans` kiểm tra dọn tiến trình khi `exit`, EOF, SIGHUP và
SIGTERM, gồm cả tiến trình cháu và tác vụ đang dừng. `process_resources`
so sánh descriptor của shell sau mỗi đợt trong 1.000 lượt lệnh và pipeline.

Khi đóng phiên có kiểm soát, minishell gửi SIGTERM cho các tác vụ còn
thuộc shell, tiếp tục tác vụ đang dừng để nó xử lý tín hiệu, rồi dùng
SIGKILL nếu tác vụ vẫn còn sống sau thời gian chờ. Khi nhận SIGHUP hoặc
SIGTERM, shell dọn tác vụ trước khi trả mã `128 + số tín hiệu`. Tác vụ
tự tách nhóm hoặc tạo phiên riêng nằm ngoài cam kết dọn nhóm. SIGKILL
gửi thẳng vào minishell không cho shell cơ hội dọn, nên dùng `--init`
khi chạy Docker.

Kiểm tra bộ nhớ với Valgrind:

```bash
make memcheck
```

Lệnh này build Debug, dùng chương trình C++ để kiểm tra bộ nhớ và descriptor bằng Valgrind,
rồi lưu log theo PID trong `build/memcheck-*/`.

---

## 🐳 Chạy bằng Docker

```bash
docker build -f docker/Dockerfile -t minishell .
printf 'printf hello | cat | wc -c\n' | docker run --init -i --rm minishell  # 5
docker run --init -it --rm minishell
```

Hoặc chạy `docker compose -f docker/docker-compose.yml run --build --rm minishell`.

---

## 🗂️ Cấu trúc dự án

```text
minishell/
├── CMakeLists.txt
├── Makefile
├── requirements.txt
├── include/minishell/
│   ├── core/              # shell, parser, executor, line editor, registry
│   └── builtins/
│       ├── core/          # cd, pwd, exit, clear, help, history, file, env, alias...
│       ├── scripting/     # script và lập lịch
│       ├── system/        # ram, cpu, uptime, procs, kill, threads
│       └── extras/        # tiện ích mở rộng
├── src/                   # mã nguồn tương ứng với include/
├── tests/                 # kiểm thử
└── docker/                # Dockerfile
```

---

## 🧠 Ý tưởng thiết kế

- **Registry**: mỗi lệnh tích hợp được đăng ký bằng tên, hàm xử lý và chuỗi trợ giúp. Shell không cần biết chi tiết của từng lệnh.
- **Executor**: lệnh đơn chạy trong shell khi cần, còn pipeline và lệnh ngoài chạy trong tiến trình con qua `fork`, `pipe`, `dup2` và `execvp`.
- **Theo dõi tác vụ**: Executor giữ PID và PGID riêng (nếu có) của từng tiến trình con trực tiếp trong pipeline và lịch chạy. `waitpid` thu hồi tiến trình kết thúc và xóa mục tương ứng. `resume --group PGID` dùng trạng thái dừng của nhóm foreground. Job Table trong báo cáo mô tả thêm số thứ tự và chuỗi lệnh gốc. Hai trường đó cùng `jobs`/`fg`/`bg` thuộc phần mở rộng.
- **Script**: chạy tuần tự các dòng trong tệp; `if`, `for` và hàm được xử lý trong `run_script`.
- **Tín hiệu**: pipeline foreground có nhóm tiến trình riêng khi chạy tương tác. Ctrl+C ngắt lệnh và Ctrl+Z trả quyền điều khiển terminal về minishell.
- **Line editor**: dùng `termios` để chỉnh sửa dòng UTF-8, di chuyển con trỏ và duyệt lịch sử.
- **Thông tin hệ thống**: đọc trực tiếp từ `/proc` (`meminfo`, `cpuinfo`, `uptime`, `<pid>/stat`, `<pid>/task`).

---

## 🗺️ Kế hoạch tiếp theo

- [x] CI với GitHub Actions (build và CTest)
- [ ] Thêm Valgrind vào CI
- [ ] Job control: `jobs`, `fg`, `bg`

---

## 👤 Tác giả

- **Họ tên:** Lê Đình Minh Dương 
- **MSSV:** *20233355*\
- **Môn học:** ET4291 - Hệ điều hành

---

## 📄 Giấy phép

Dự án phục vụ mục đích học tập trong môn Hệ điều hành.
