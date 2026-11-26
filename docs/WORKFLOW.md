# Luồng hoạt động của Minishell

Minishell nhận dòng lệnh từ terminal hoặc stdin, phân tích cú pháp, thực thi lệnh và trả mã trạng thái. Khi chạy tương tác, shell hiển thị dấu nhắc và hỗ trợ lịch sử lệnh.

## Sơ đồ tổng quan

```mermaid
flowchart TD
    A["Khởi tạo shell"] --> B{"Phiên còn chạy?"}
    B -->|Có| C["Thu hồi tiến trình nền đã kết thúc"]
    C --> D["Đọc dòng lệnh"]
    D --> E{"Đọc được dòng và chưa có tín hiệu kết thúc?"}
    E -->|Có| F{"Dòng trắng hoặc chú thích?"}
    F -->|Có| B
    F -->|Không| G{"Phân tích cú pháp thành công?"}
    G -->|Không| H["Báo lỗi cú pháp và lưu mã 2"]
    H --> B
    G -->|Có| I["Mở rộng alias và thực thi"]
    I --> J["Lưu mã trạng thái"]
    J --> B
    B -->|Không| K["Dọn và thu hồi tiến trình"]
    E -->|Không| K
    K --> L["Trả mã thoát"]
```

## Luồng xử lý một dòng lệnh

1. **Khởi tạo.** [main.cpp](../src/main.cpp) tạo đối tượng `Shell`. Shell đăng ký các lệnh tích hợp (builtin), thiết lập xử lý tín hiệu và cấu hình Linux subreaper để có thể nhận nuôi tiến trình con gián tiếp khi cha của chúng thoát.
2. **Đọc đầu vào.** Vòng lặp thu hồi các tiến trình nền đã kết thúc, rồi đọc dòng tiếp theo. Shell bỏ qua dòng trắng và không thực thi dòng chú thích. [shell.cpp](../src/core/shell.cpp) · [line_editor.cpp](../src/core/line_editor.cpp)
3. **Phân tích cú pháp.** Parser chuyển dòng lệnh thành danh sách lệnh trong pipeline, kèm đối số, chuyển hướng và cờ chạy nền. Nếu cú pháp sai, shell báo lỗi và đặt mã trạng thái thành `2`. Nếu hợp lệ, shell mở rộng alias trước khi gọi Executor. [parser.cpp](../src/core/parser.cpp) · [shell.cpp](../src/core/shell.cpp)
4. **Thực thi.** Builtin chạy trực tiếp trong shell khi cần thay đổi trạng thái của phiên, ví dụ `cd`. Với lệnh ngoài, Executor tạo tiến trình con bằng `fork` và chạy chương trình bằng `execvp`. Pipeline dùng `pipe` và `dup2` để nối đầu ra của một lệnh với đầu vào của lệnh kế tiếp. Chuyển hướng thay đổi descriptor đầu vào hoặc đầu ra theo cú pháp lệnh. [executor.cpp](../src/core/executor.cpp)
5. **Trả trạng thái.** Shell chờ tác vụ foreground và lưu mã trạng thái để dùng cho vòng lặp tiếp theo. Tác vụ nền cho phép shell tiếp tục nhận lệnh. Khi chạy tương tác, Ctrl+C ngắt tác vụ foreground và Ctrl+Z tạm dừng tác vụ để trả quyền điều khiển terminal về shell. [executor.cpp](../src/core/executor.cpp)

## Ví dụ pipeline

Với `cat input.txt | wc -l > count.txt`, Parser tạo hai lệnh. Executor nối stdout của `cat` vào stdin của `wc` qua pipe và chuyển stdout của `wc` vào `count.txt`. Shell chờ pipeline foreground trước khi nhận lệnh kế tiếp.

## Kết thúc phiên

Khi gặp `exit`, hết dữ liệu đầu vào hoặc nhận tín hiệu kết thúc, vòng lặp dừng và shell gọi `Executor::shutdown()` để dọn tiến trình. `waitpid` thu hồi trạng thái của tiến trình đã kết thúc. Shell báo lỗi nếu quá thời gian dọn. [shell.cpp](../src/core/shell.cpp) · [executor.cpp](../src/core/executor.cpp)
