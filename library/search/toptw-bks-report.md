# Tìm BKS hiện hành cho benchmark TOPTW (KU Leuven)

Ngày tìm: 2026-12-20. Mục tiêu: lấy giá trị BKS theo từng instance và từng m để so với solver memetic.

## Kết quả chính

- Chỉ trích được **một bảng BKS đã đọc trực tiếp từ toàn văn**: Bảng 13 của Gunawan và cộng sự (2017),
  gồm 50 cặp (instance, m) mà bài báo đó lập kỷ lục mới. Đã lưu ở `data/bks_gunawan2017.csv`.
- **Chưa lấy được BKS sau 2017.** Bài mới nhất có khả năng chứa bảng đầy đủ (Amarouche và cộng sự, 2020)
  không tải được: HAL và ScienceDirect chặn truy cập tự động. OPLIB (SMU) cũng chặn.

## Bài hạt nhân

| Tier | Venue | Năm | Cite | Tiêu đề | Link | Toàn văn |
|---|---|---|---|---|---|---|
| chưa xác minh | Journal of the Operational Research Society | 2017 | 53 | Well-tuned algorithms for the Team Orienteering Problem with Time Windows (Gunawan, Lau, Vansteenwegen, Lu) | https://doi.org/10.1057/s41274-017-0244-1 | Đã đọc (bản lirias.kuleuven.be) |
| chưa xác minh | Computers & Operations Research | 2020 | 26 | Effective neighborhood search with optimal splitting and adaptive memory for the team orienteering problem with time windows (Amarouche, Guibadj, Chaalal, Moukrim) | https://doi.org/10.1016/j.cor.2020.105039 | Không tải được (hal-02890475) |
| chưa xác minh | Computers & Industrial Engineering | 2019 | 26 | An evolution strategy approach to the team orienteering problem with time windows (Karabulut, Tasgetiren) | https://doi.org/10.1016/j.cie.2019.106109 | Chưa đọc (không có bản mở) |
| chưa xác minh | Lecture Notes in Computer Science | 2017 | 19 | An Effective Large Neighborhood Search for the Team Orienteering Problem with Time Windows (Schmid, Ehmke) | https://doi.org/10.1007/978-3-319-68496-3_1 | Chưa đọc (không có bản mở) |

## Bài bối cảnh

| Tier | Venue | Năm | Cite | Tiêu đề | Link |
|---|---|---|---|---|---|
| chưa xác minh | European Journal of Operational Research | 2016 | 822 | Orienteering Problem: A survey of recent variants, solution approaches and applications | https://lirias.kuleuven.be/retrieve/6635ac05-7e22-45e9-b3d6-93eb9f17d40a |
| chưa xác minh | Computers & Industrial Engineering | 2014 | 81 | An artificial bee colony algorithm approach for the team orienteering problem with time windows | https://doi.org/10.1016/j.cie.2014.06.004 |
| chưa xác minh | Computers & Industrial Engineering | 2017 | 59 | A constraint programming approach for the team orienteering problem with time windows | (xem toptw-bks.md) |
| chưa xác minh | Computers & Industrial Engineering | 2018 | 24 | ADOPT: Combining parameter tuning and Adaptive Operator Ordering for solving a class of Orienteering Problems | (xem toptw-bks.md) |
| preprint | arXiv | 2025 | - | A survey of the orienteering problem: model evolution, algorithmic advances, and future directions | https://arxiv.org/pdf/2512.16865 |

Danh sách thô 131 bài: `library/search/toptw-bks.md` và `.json`.

## Đã quét những gì

- Truy vấn: "team orienteering problem with time windows"; "TOPTW best known solutions new benchmark results";
  "orienteering problem time windows metaheuristic Solomon Cordeau instances"; "team orienteering time windows survey".
- Khung thời gian: từ 2014.
- Nguồn: OpenAlex và arXiv chạy được. **Semantic Scholar bị bỏ qua** ở cả bốn truy vấn (lỗi 429).
- Trục "hạn chế/phê phán" và "ứng dụng" không chạy riêng vì mục tiêu là tìm bảng số liệu, không phải tìm gap.
- **Chưa xác minh hạng venue** trên Scimago/CORE cho bất kỳ bài nào.

## Nghi ngờ còn sót

- BKS sau 2017: Amarouche 2020, Karabulut & Tasgetiren 2020 và các bài sau đó nhiều khả năng đã nâng nhiều giá trị.
- Hu & Lim 2014 (I3CH) không xuất hiện trong kết quả tìm kiếm; chưa đọc.
- Bảng BKS đầy đủ cho cả 304 cặp (76 instance × m = 1..4) chưa có; bảng của Gunawan chỉ phủ 50 cặp.

## Cập nhật: đã đọc Amarouche và cộng sự (2020)

Người dùng cung cấp bản PDF (hal-02890475). Bài báo không có bảng BKS theo từng instance cho toàn bộ
benchmark; chỉ có Bảng 8 liệt kê 57 giá trị BKS mới do MS-ILS tìm ra (20 cặp Solomon, 37 cặp Cordeau).
Đã lưu ở `data/bks_amarouche2020.csv`. Kết quả so sánh: `results/bench_memetic_vs_amarouche2020.csv`.
Vẫn chưa có bảng BKS đầy đủ cho cả 304 cặp và chưa kiểm tra các bài sau 2020.
