# TOPTW – Tính toán tiến hóa

Parser, checker, ILS baseline và thuật toán Memetic (C++17, không dùng thư viện ngoài) cho bài toán
Team Orienteering Problem with Time Windows.

## Build

```
make
```

Sinh ra `bin/memetic` (solver chính), `bin/ils` (baseline) và `bin/checker`.

## Chạy

```
bin/memetic <instance> -m <số xe> [--seed S] [--time giây] [--out file] [--log file.csv]
            [--decimals auto|exact|K] [--pop P] [--edu N]
bin/ils <instance> -m <số xe> [--seed S] [--time giây] [--out file] [--log file.csv]
        [--decimals auto|exact|K] [--no-improve N]
bin/checker <instance> <solution> -m <số xe> [--decimals auto|exact|K]
```

- `--time`: mặc định 55 giây (chừa biên cho hạn 60 giây của đề).
- `--out`: file nghiệm, được ghi lại mỗi khi tìm thấy nghiệm tốt hơn. Không có `--out` thì in ra stdout khi kết thúc.
- `--log`: CSV `time_s,profit` để vẽ biểu đồ hội tụ.
- `--decimals`: số chữ số thập phân giữ lại khi cắt khoảng cách Euclid. `auto` dùng 2 cho file tên bắt đầu bằng `p` (Cordeau `pr*`), 1 cho các file còn lại (Solomon); `exact` là không cắt.
- `--pop`: kích thước quần thể (mặc định 8); `--edu`: số vòng LNS cho mỗi cá thể con (mặc định 400).
- `checker` trả mã thoát 0 nếu nghiệm hợp lệ, 1 nếu không.

Ví dụ:

```
python3 tools/gen_instance.py 100 1 > data/test100.txt
bin/ils data/test100.txt -m 2 --seed 42 --time 10 --out sol.txt --log conv.csv
bin/checker data/test100.txt sol.txt -m 2
```

## Định dạng dữ liệu

Định dạng KU Leuven: hai dòng tiêu đề, sau đó mỗi đỉnh một dòng
`i x y d S f a list O C`; đỉnh 0 là depot, `Tmax` là giờ đóng của depot.
`tools/gen_instance.py` chỉ sinh dữ liệu thử nghiệm, không phải benchmark chính thức.

## Cấu trúc

- `src/toptw.hpp`: đọc instance, tính ma trận thời gian, kiểm tra nghiệm, đọc/ghi nghiệm.
- `src/memetic.cpp`: thuật toán Memetic: quần thể, lai ghép theo tuyến và cắt theo thời gian, giáo dục bằng LNS + mô phỏng luyện kim, tìm kiếm cục bộ (Replace, Or-opt, 2-opt, Relocate), kho tuyến và ghép tuyến bằng nhánh cận.
- `src/ils.cpp`: ILS baseline (chèn theo profit²/shift với MaxShift, shake gỡ đoạn liên tiếp).
- `src/checker.cpp`: checker độc lập.

## Dữ liệu benchmark

`data/` chứa 105 instance tải từ trang KU Leuven (https://www.mech.kuleuven.be/en/mim/op):
Solomon 100 khách (`c1*`, `r1*`, `rc1*`, `c2*`, `r2*`, `rc2*`), Solomon 50 khách (`50_*`),
Cordeau (`pr01`–`pr20`), cùng `synthetic_test100.txt` là dữ liệu tự sinh.

`data/reference_kuleuven_2010.csv` là cột "Best" trong file kết quả năm 2010 của KU Leuven
cho m = 1..4. Đây là giá trị tham chiếu cũ, không phải BKS hiện hành.

## Benchmark

```
python3 tools/bench.py --solver memetic --time 55 --seeds 42,123,2026,777,999 --m 1,2,3,4 --jobs 6 c101 r101 pr01
```

Mỗi nghiệm được kiểm tra lại bằng `bin/checker`; kết quả ghi vào `results/bench_<solver>.csv`.
