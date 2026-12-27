# TOPTW – Thuật toán Memetic

Lời giải cho bài toán **Team Orienteering Problem with Time Windows (TOPTW)**, học phần
Tính toán tiến hóa. Viết bằng C++17, không dùng thư viện ngoài, chạy trên 1 core.

Repo gồm:

- `bin/memetic`: solver chính (thuật toán Memetic).
- `bin/ils`: baseline Iterated Local Search để so sánh.
- `bin/msils`: bản cài lại MS-ILS của Amarouche và cộng sự (2020), dùng làm đối chứng.
- `bin/checker`: bộ kiểm tra nghiệm độc lập.

## Mục lục

1. [Bài toán](#1-bài-toán)
2. [Tổng quan thuật toán](#2-tổng-quan-thuật-toán)
3. [Biểu diễn nghiệm và kiểm tra khả thi O(1)](#3-biểu-diễn-nghiệm-và-kiểm-tra-khả-thi-o1)
4. [Khởi tạo quần thể](#4-khởi-tạo-quần-thể)
5. [Lai ghép](#5-lai-ghép)
6. [Giáo dục: phá – dựng lại với mô phỏng luyện kim](#6-giáo-dục-phá--dựng-lại-với-mô-phỏng-luyện-kim)
7. [Tìm kiếm cục bộ](#7-tìm-kiếm-cục-bộ)
8. [Kho tuyến và ghép tuyến](#8-kho-tuyến-và-ghép-tuyến)
9. [Quản lý quần thể](#9-quản-lý-quần-thể)
10. [Bảo đảm nghiệm hợp lệ](#10-bảo-đảm-nghiệm-hợp-lệ)
11. [Baseline ILS](#11-baseline-ils)
12. [Kết quả thực nghiệm](#12-kết-quả-thực-nghiệm)
13. [Build và chạy](#13-build-và-chạy)
14. [Dữ liệu](#14-dữ-liệu)
15. [Hạn chế và việc còn lại](#15-hạn-chế-và-việc-còn-lại)
16. [Tài liệu tham khảo](#16-tài-liệu-tham-khảo)

## 1. Bài toán

Cho `n` khách hàng, một depot và tối đa `m` xe. Khách `i` có lợi ích `p_i`, thời gian phục vụ
`s_i` và cửa sổ thời gian `[a_i, b_i]`. Mỗi xe đi một tuyến bắt đầu và kết thúc tại depot,
phải về trước hạn `Tmax`. Xe được đến sớm và chờ, nhưng phải bắt đầu phục vụ không muộn hơn
`b_i`. Mỗi khách được phục vụ nhiều nhất một lần và không bắt buộc phục vụ hết.

Mục tiêu: **tối đa tổng lợi ích của các khách được phục vụ.**

## 2. Tổng quan thuật toán

Thuật toán là một **Memetic Algorithm**: giải thuật di truyền trạng thái ổn định (steady-state),
trong đó mỗi cá thể con được cải thiện bằng một pha tìm kiếm lân cận trước khi vào quần thể.

```
lặp cho đến hết thời gian:                       # mỗi vòng là một pha
    Khởi tạo quần thể P mới (8 cá thể) bằng chèn tham lam ngẫu nhiên + giáo dục
    lặp:
        A ← chọn giải đấu nhị phân từ P;  B ← chọn ngẫu nhiên từ P
        C ← LaiGhép(A, B)                    # theo tuyến hoặc cắt theo thời gian
        C ← TìmKiếmCụcBộ(C)
        C ← GiáoDục(C)                       # 400 vòng phá – dựng lại + mô phỏng luyện kim
        đưa các tuyến của C vào kho tuyến
        cập nhật P bằng C
        mỗi 3 thế hệ (khi m ≥ 2):
            S ← GhépTuyến(kho tuyến)         # chọn m tuyến rời nhau tốt nhất
            S ← GiáoDục(TìmKiếmCụcBộ(S));  cập nhật P bằng S
        nếu pha trì trệ: lưu 2 cá thể tốt nhất và kho tuyến của pha, sang pha mới
        từ 75% thời gian: gộp cá thể tinh hoa và kho tuyến của mọi pha vào P, chạy đến hết giờ
```

Ánh xạ với yêu cầu của đề:

| Yêu cầu của đề | Thành phần tương ứng |
|---|---|
| Biểu diễn nghiệm, khởi tạo quần thể | Mục 3, 4 |
| Toán tử lai ghép, đột biến | Lai ghép (mục 5); phá – dựng lại đóng vai trò đột biến (mục 6) |
| Bảo đảm tính khả thi với cửa sổ thời gian | Mọi toán tử chỉ sinh nghiệm khả thi (mục 3, 10) |
| Chiến lược cải tiến chất lượng nghiệm | Giáo dục, tìm kiếm cục bộ, ghép tuyến (mục 6, 7, 8) |

## 3. Biểu diễn nghiệm và kiểm tra khả thi O(1)

**Biểu diễn.** Một nghiệm gồm `m` tuyến, mỗi tuyến là dãy khách theo thứ tự phục vụ, cùng một
mảng đánh dấu khách đã được phục vụ. Thuật toán không dùng hàm phạt: nghiệm luôn khả thi.

**Lịch trình tuyến.** Với mỗi khách ở vị trí `j` trong tuyến, lưu:

- `start_j`: thời điểm bắt đầu phục vụ, `start_j = max(a_j, đến_j)`;
- `wait_j`: thời gian chờ, `wait_j = start_j − đến_j`;
- `maxShift_j`: lượng tối đa có thể lùi `start_j` mà cả phần còn lại của tuyến vẫn khả thi:

```
maxShift_j = min( b_j − start_j ,  wait_{j+1} + maxShift_{j+1} )
```

Với khách cuối tuyến, vế phải thứ hai là `Tmax − (thời điểm về depot)`.

**Chèn khách `k` vào giữa `i` và `j`.** Độ dịch gây ra cho `j` là

```
shift = t(i,k) + wait_k + s_k + t(k,j) − t(i,j)
```

Phép chèn khả thi khi và chỉ khi `start_k ≤ b_k` và `shift ≤ wait_j + maxShift_j`. Nhờ vậy mỗi
vị trí chèn được kiểm tra trong O(1) thay vì phải mô phỏng lại cả tuyến. Kỹ thuật này theo
Vansteenwegen và cộng sự (2009).

**Số học nguyên.** Mọi đại lượng thời gian được lưu bằng số nguyên 64-bit, đơn vị 10⁻⁶. Khoảng
cách Euclid được cắt (làm tròn xuống) theo quy ước KU Leuven: 1 chữ số thập phân cho Solomon,
2 chữ số cho Cordeau. Việc so sánh với cửa sổ thời gian vì thế không phụ thuộc sai số dấu phẩy
động.

**Tiền xử lý.** Khách có lợi ích 0, hoặc không thể phục vụ ngay cả khi đi thẳng từ depot rồi
quay về, bị loại khỏi danh sách ứng viên.

## 4. Khởi tạo quần thể

Mỗi cá thể ban đầu được tạo bằng **chèn tham lam ngẫu nhiên hóa**:

1. Với mỗi khách chưa phục vụ `k`, tìm vị trí chèn khả thi có `shift` nhỏ nhất trong từng tuyến.
2. Tính điểm `ratio = p_k^α / shift × (1 + nhiễu × u)`, với `u` ngẫu nhiên đều trong [0, 1).
3. Chèn khách có điểm cao nhất, lặp lại đến khi không chèn được nữa.

Khi khởi tạo, `α` được chọn ngẫu nhiên trong {1, 2, 3} và `nhiễu = 0,5` để các cá thể khác nhau.
Sau đó cá thể qua tìm kiếm cục bộ và 200 vòng giáo dục.

Để nhanh, vị trí chèn tốt nhất được lưu trong một bộ nhớ đệm theo cặp (khách, tuyến). Mỗi tuyến
mang một số phiên bản, đổi mỗi khi tuyến thay đổi; kết quả đệm được dùng lại chừng nào phiên bản
còn khớp, kể cả giữa các vòng phá – dựng lại. Sau mỗi lần chèn chỉ tính lại cho tuyến vừa thay
đổi, và bỏ qua các khách vốn đã không chèn được vào tuyến đó. Trên `pr15` với 4 xe, cải tiến này
tăng số vòng phá – dựng lại mỗi giây lên khoảng 5,6 lần.

Các tối ưu tốc độ bổ sung (trên `pr20` với 4 xe, số vòng phá – dựng lại mỗi giây tăng thêm khoảng
3 lần):

- **Thu hẹp vùng dò vị trí chèn.** Thời điểm bắt đầu muộn nhất của các khách tăng dần dọc tuyến,
  nên vị trí đầu tiên còn chèn được tìm bằng tìm nhị phân; vòng dò dừng khi xe rời khách trước
  muộn hơn giờ đóng cửa của `k`.
- **Loại sớm theo độ trễ.** Chèn `k` làm tuyến trễ ít nhất `s_k` trừ sai số do cắt khoảng cách.
  Nếu giá trị này lớn hơn độ trễ cho phép lớn nhất của tuyến thì bỏ qua cả tuyến trong O(1).
- **Đánh giá lười.** Sau mỗi lần chèn, các giá trị của tuyến vừa đổi chỉ bị đánh dấu là cũ. Một
  ứng viên chỉ được tính lại khi giá trị cũ của nó còn cao hơn ứng viên tốt nhất hiện có. Bước chèn
  vẫn chỉ kết thúc khi không còn khách nào chèn được.
- **Đệm cho Replace và tìm kiếm cục bộ.** Kết quả Replace được đệm theo (khách, phiên bản tuyến).
  Tuyến hoặc cặp tuyến đã được tìm kiếm cục bộ quét hết mà không cải thiện thì không quét lại
  chừng nào nội dung chưa đổi.
- **Or-opt và 2-opt chỉ mô phỏng đoạn bị đổi**, rồi dừng ngay khi lịch trình trùng lại lịch cũ.

## 5. Lai ghép

Hai toán tử, chọn ngẫu nhiên với xác suất bằng nhau (khi `m = 1` chỉ dùng toán tử thứ hai).

**Lai ghép theo tuyến.** Con giữ nguyên một số tuyến ngẫu nhiên của cha A (từ 1 đến `m − 1`
tuyến). Các tuyến còn lại lấy từ cha B, ưu tiên tuyến còn nhiều lợi ích nhất sau khi bỏ các
khách đã có trong con.

**Lai ghép cắt theo thời gian.** Chọn ngẫu nhiên một mốc `τ` trong khoảng 15%–85% của `Tmax`.
Mỗi tuyến con lấy phần đầu của tuyến A (các khách bắt đầu phục vụ không muộn hơn `τ`), rồi nối
lần lượt các khách của một tuyến B bắt đầu phục vụ sau `τ`, bỏ qua khách trùng hoặc khách nối
vào làm tuyến mất khả thi. Toán tử này giữ được cấu trúc thời gian của cả hai cha, phù hợp với
bài toán có cửa sổ thời gian, và dùng được cả khi chỉ có một xe.

Sau cả hai kiểu lai ghép, con được lấp đầy bằng chèn tham lam.

## 6. Giáo dục: phá – dựng lại với mô phỏng luyện kim

Đây là thành phần "memetic" chính và cũng đóng vai trò đột biến. Mỗi cá thể con trải qua 400
vòng (tham số `--edu`):

1. **Phá.** Gỡ một phần khách khỏi nghiệm hiện tại bằng một trong ba cách:

   | Cách phá | Xác suất | Nội dung |
   |---|---|---|
   | Gỡ đoạn | 40% | Gỡ một đoạn khách liên tiếp trong tuyến (dài tối đa 1/4 tuyến; 5% số lần gỡ cả tuyến). Mỗi tuyến bị chọn với xác suất 0,7 và luôn có ít nhất một tuyến bị gỡ. |
   | Gỡ ngẫu nhiên | 30% | Gỡ ngẫu nhiên từ 1 đến 10% số khách đang phục vụ. |
   | Gỡ theo vùng | 30% | Chọn một khách hạt giống, gỡ các khách đang phục vụ gần nó nhất (cùng số lượng như trên). |

   Trong 10% số vòng, mức phá được nâng lên để thoát cực trị địa phương: gỡ tới 30% số khách
   đang phục vụ, hoặc đoạn dài tới 1/2 tuyến.

2. **Dựng lại.** Chèn tham lam ngẫu nhiên hóa như mục 4, với `α` ngẫu nhiên trong {1, 2, 3};
   nhiễu 0,2 trong 3/4 số lần và 1,0 trong 1/4 số lần.
3. **Replace**, rồi chèn lại nếu Replace có thay đổi (mục 7). Bước này chỉ chạy khi nghiệm mới kém
   nghiệm hiện tại không quá hai lần lợi ích trung bình của một khách.
4. Nếu nghiệm mới không kém nghiệm hiện tại, chạy **tìm kiếm cục bộ đầy đủ** (mục 7).
5. **Chấp nhận theo mô phỏng luyện kim.** Với `Δ = lợi ích mới − lợi ích hiện tại`: chấp nhận
   nếu `Δ ≥ 0`, ngược lại chấp nhận với xác suất `exp(Δ / T)`. Nhiệt độ giảm tuyến tính từ
   `T₀ = c × (lợi ích trung bình của một khách)` về 0 trong suốt pha giáo dục. Hệ số `c` đặt theo số khách `n` của instance:
   0,3 khi `n ≤ 100`, tăng đều đến 1,0 khi `n ≥ 200`.

Pha giáo dục trả về nghiệm tốt nhất nó gặp, không phải nghiệm cuối cùng.

## 7. Tìm kiếm cục bộ

Thủ tục tìm kiếm cục bộ lặp tối đa 3 vòng các bước dưới đây, dừng khi lợi ích không tăng nữa.

| Toán tử | Mục đích | Nội dung |
|---|---|---|
| Or-opt trong tuyến | Rút ngắn tuyến | Dời một khách sang vị trí khác cách tối đa 6 vị trí; nhận nếu tuyến khả thi và về depot sớm hơn. |
| 2-opt trong tuyến | Rút ngắn tuyến | Đảo một đoạn dài tối đa 7 khách; cùng tiêu chí nhận. |
| Relocate giữa các tuyến | Rút ngắn tuyến | Chuyển một khách sang tuyến khác nếu tổng thời điểm về depot của hai tuyến giảm. |
| 2-opt* giữa các tuyến | Rút ngắn tuyến | Hai tuyến trao đổi phần đuôi cho nhau; kiểm tra khả thi O(1) nhờ `maxShift`, nhận nếu tổng thời điểm về depot giảm. |
| Insert | Tăng lợi ích | Chèn tham lam không nhiễu với `α = 2`. |
| Replace | Tăng lợi ích | Thay một khách đang phục vụ bằng một khách chưa phục vụ có lợi ích cao hơn tại cùng vị trí; kiểm tra khả thi O(1) nhờ `maxShift`. |

Bốn toán tử đầu không trực tiếp tăng lợi ích: chúng giải phóng thời gian trên tuyến để Insert và
Replace có chỗ đưa thêm khách vào.

### Quy hoạch động trên một tuyến

Từng tuyến được tối ưu lại bằng quy hoạch động mỗi khi pha giáo dục tìm được nghiệm tốt nhất mới, và
với xác suất 1/8 ở đầu mỗi vòng tìm kiếm cục bộ:

1. Chọn tối đa 16 khách chưa phục vụ có tỉ số (đường vòng + thời gian phục vụ) / lợi ích nhỏ nhất,
   đặt mỗi khách vào khe của tuyến có đường vòng nhỏ nhất. Kết quả là một dãy gồm khách của tuyến xen
   với các ứng viên.
2. Tìm dãy con có lợi ích lớn nhất mà vẫn khả thi. Mỗi khách giữ một tập nhãn (thời điểm rời khách,
   lợi ích), lọc Pareto: nhãn rời muộn hơn mà lợi ích không cao hơn bị loại. Các tập nhãn luôn được
   giữ ở dạng đã sắp xếp và được trộn vào nhau, và nhãn nào không còn khả năng đạt lợi ích hiện tại
   của tuyến thì bị bỏ; kết quả vẫn là tối ưu chính xác cho dãy đã cho.
3. Nhận kết quả nếu lợi ích tăng, hoặc bằng mà về depot sớm hơn.

Một lần gọi có thể bỏ vài khách và thêm vài khách khác cùng lúc, điều mà phá – dựng lại tham lam ít
khi làm được.

### Lấy khách của tuyến khác

Với xác suất 1/8 ở vòng đầu của tìm kiếm cục bộ (khi `m ≥ 2`), một tuyến chọn ngẫu nhiên chạy quy
hoạch động với tập ứng viên gồm cả khách đang nằm ở tuyến khác (điểm xếp hạng của các khách này bị
nhân đôi). Khách được chọn bị rút khỏi tuyến cũ; các tuyến còn lại được chèn lại và chạy quy hoạch
động. Nước đi chỉ được nhận nếu tổng lợi ích tăng, nếu không thì hoàn tác. Trên instance mà nước đi
thành công dưới 3% sau 200 lần thử, tần suất giảm còn 1/64.

## 8. Kho tuyến và ghép tuyến

Áp dụng khi `m ≥ 2`, theo ý tưởng tái tổ hợp tuyến của I3CH (Hu và Lim, 2014).

- **Kho tuyến.** Mọi tuyến của các cá thể đã qua giáo dục, và của mỗi nghiệm tốt hơn tìm thấy
  trong pha giáo dục, được lưu lại, mỗi tập khách chỉ lưu
  một tuyến. Khi kho vượt 6000 tuyến thì giữ lại 3000 tuyến có lợi ích cao nhất.
- **Ghép tuyến.** Mỗi 3 thế hệ, tìm `m` tuyến đôi một không chung khách có tổng lợi ích lớn
  nhất. Đây là bài toán đóng gói tập hợp (set packing), được giải bằng **nhánh cận tự cài với cận
  Lagrange**, không cần bộ giải LP/MIP:
  1. Gán cho mỗi khách `k` một giá `λ_k ≥ 0`. Giá trị rút gọn của tuyến `r` là `lợi ích(r) − Σ λ_k` trên
     các khách của nó. Khi bỏ ràng buộc không trùng khách, tổng mọi `λ_k` cộng `m` giá trị rút gọn
     dương lớn nhất là một cận trên cho mọi cách ghép.
  2. Giảm cận này bằng 150 bước dưới gradient: khách bị nhiều tuyến được chọn tranh nhau thì tăng giá,
     khách không ai chọn thì giảm giá. Giá được giữ lại làm điểm xuất phát cho lần ghép sau.
  3. Duyệt các tuyến theo giá trị rút gọn giảm dần; cắt nhánh khi `Σ λ + giá trị rút gọn đã chọn +
     tổng các giá trị rút gọn lớn nhất còn có thể thêm` không vượt được kết quả tốt nhất.
  4. Tập khách của mỗi tuyến lưu dạng bitset; giới hạn 400 000 nút mỗi lần gọi.

  Bản trước dùng cận `(số tuyến còn thiếu) × lợi ích tuyến đang xét` và ghép mỗi 10 thế hệ. Cận đó bỏ
  qua việc các tuyến tốt thường trùng khách nên cắt được ít; chạy lại bằng `LAGPACK=0 PACK=10`.

Nghiệm ghép được lấp đầy, qua tìm kiếm cục bộ và giáo dục, rồi vào quần thể. Bước này cho phép
kết hợp các tuyến tốt tìm thấy ở những thời điểm và cá thể khác nhau.

## 9. Quản lý quần thể

- **Kích thước:** 8 cá thể (tham số `--pop`).
- **Chọn lọc:** cha A qua giải đấu nhị phân, cha B chọn ngẫu nhiên.
- **Không trùng lặp:** mỗi nghiệm có một chữ ký là XOR các số ngẫu nhiên 64-bit gắn với từng
  khách được phục vụ. Cá thể có cùng tập khách với một cá thể đã có sẽ bị loại.
- **Thay thế:** cá thể mới thay cá thể kém nhất nếu không kém hơn nó.
- **Chạy theo pha:** mỗi pha bắt đầu bằng một quần thể hoàn toàn mới và một kho tuyến riêng. Pha
  dừng khi thời gian không cải thiện vượt quá `max(4% giới hạn thời gian, thời gian pha đã cần để
  đạt nghiệm tốt nhất của nó)`. Khi đó 2 cá thể tốt nhất và 2000 tuyến lợi ích cao nhất của pha
  được lưu lại. Cá thể tốt nhất không được giữ trong quần thể mới, để pha sau không bị kéo về vùng
  cũ.
- **Pha gộp:** từ 75% giới hạn thời gian, các cá thể đã lưu và kho tuyến của mọi pha được đưa vào
  quần thể đang chạy; từ đó không khởi động lại nữa. Bước ghép tuyến lúc này kết hợp được các
  tuyến tìm thấy ở những pha độc lập với nhau.

## 10. Bảo đảm nghiệm hợp lệ

- **Toán tử chỉ sinh nghiệm khả thi.** Mọi phép chèn, thay thế, di chuyển đều được kiểm tra
  trước khi áp dụng.
- **Sửa sau khi gỡ khách.** Vì khoảng cách bị cắt bớt chữ số thập phân, bất đẳng thức tam giác
  có thể bị vi phạm nhẹ, nên việc gỡ một khách về lý thuyết có thể làm xe đến khách sau muộn hơn.
  Sau mỗi lần gỡ, tuyến được tính lại và khách nào vi phạm sẽ bị loại.
- **Checker nội bộ.** Trước khi ghi nhận một nghiệm tốt nhất mới, solver kiểm tra lại toàn bộ
  nghiệm bằng chính hàm của `bin/checker`. Nghiệm không qua được sẽ bị bỏ.
- **Ghi nghiệm bất cứ lúc nào.** Mỗi lần có nghiệm tốt hơn, file kết quả được ghi vào file tạm
  rồi đổi tên, nên nếu bị dừng giữa chừng vẫn còn nguyên nghiệm hợp lệ gần nhất.
- **Tự dừng.** Mặc định solver dừng ở 55 giây, chừa biên cho hạn 60 giây của đề.

## 11. Baseline ILS

`bin/ils` cài Iterated Local Search theo Vansteenwegen và cộng sự (2009):

- chèn tham lam theo `p² / shift` đến khi không chèn được nữa;
- shake: gỡ `s` khách liên tiếp ở mỗi tuyến, `s` tăng dần từ 1 đến `n / (3m)` rồi quay về 1;
- sau 150 vòng không cải thiện thì quay về nghiệm tốt nhất.

Khác bản gốc: vị trí bắt đầu gỡ là ngẫu nhiên theo seed, và thuật toán chạy tiếp đến hết giờ
thay vì dừng.

### MS-ILS cài lại

`bin/msils` (`src/msils.cpp`) cài lại MS-ILS theo mô tả trong Amarouche và cộng sự (2020). Đây không
phải mã nguồn của tác giả (bài báo không công bố mã). Các thành phần theo đúng bài báo:

- chèn tốt nhất (BIA) theo `shift / p^α`, `α ∈ [1,8; 2,8]`, kiểm tra khả thi O(1);
- khởi tạo bộ nhớ bằng gỡ đoạn song song rồi chèn lại, dừng sau 1000 vòng không cải thiện;
- bộ nhớ thích nghi `80 × m` tuyến, gắn nhãn (lợi ích, thời lượng) của nghiệm chứa tuyến;
- dựng giant tour từ bộ nhớ bằng roulette, split tối ưu bằng quy hoạch động trên các tuyến bão hòa;
- vòng ILS 4 lần: xoay vòng giant tour, split, tìm kiếm cục bộ, cập nhật bộ nhớ;
- tìm kiếm cục bộ chọn ngẫu nhiên trong 7 lân cận: shift và swap trên giant tour (đánh giá bằng
  split tham lam), Or-opt, 2-opt*, gỡ – chèn lại ngẫu nhiên, tuần tự và song song;
- dừng khi `2 × n / m` vòng liên tiếp không thêm được tuyến mới vào bộ nhớ.

Những chỗ bài báo không nói rõ và bản cài này tự chọn (đánh dấu `GIA DINH` trong mã):

- `α` được rút ngẫu nhiên ở mỗi lần gọi BIA;
- tuyến trùng lặp không được thêm lại vào bộ nhớ; khi bộ nhớ đầy, tuyến mới chỉ vào nếu nhãn tốt
  hơn hẳn tuyến yếu nhất;
- shift và swap thử mọi vị trí đích cho một khách chọn ngẫu nhiên, nhận nước đi cải thiện đầu tiên;
- trọng số roulette là lợi ích của nghiệm chứa tuyến.

Với `--stop restart`, khi đạt tiêu chí dừng thuật toán chạy lại từ đầu và giữ nghiệm tốt nhất cho
đến hết giờ, để dùng hết quỹ thời gian như Memetic.

## 12. Kết quả thực nghiệm

Cấu hình: 12 instance × `m` ∈ {1, 2, 3, 4} = 48 lần chạy, 55 giây mỗi lần, seed 42, chạy 6 tiến
trình song song trên máy cá nhân (macOS). Mọi nghiệm được `bin/checker` xác nhận hợp lệ.

"Tham chiếu" là cột "Best" trong file kết quả năm 2010 trên trang KU Leuven. **Đây không phải
BKS hiện hành**; vượt giá trị này chưa nói lên khoảng cách tới các kết quả tốt nhất đã công bố.

| | ILS | Memetic |
|---|---|---|
| Nghiệm hợp lệ | 48/48 | 48/48 |
| Đạt hoặc vượt tham chiếu | 45/48 | 48/48 |
| Chênh lệch trung bình so với tham chiếu | +1,37% | +2,54% |
| Tổng lợi ích 48 lần chạy | 46 312 | 46 945 |

So trực tiếp, Memetic tốt hơn ILS ở 25 lần chạy, bằng ở 23 và không lần nào kém hơn. Một số
trường hợp tiêu biểu:

| Instance | m | Tham chiếu | ILS | Memetic |
|---|---|---|---|---|
| r101 | 1 | 198 | 182 | 198 |
| rc101 | 4 | 796 | 798 | 811 |
| rc201 | 3 | 1657 | 1669 | 1698 |
| pr05 | 4 | 1682 | 1749 | 1854 |
| pr15 | 3 | 1501 | 1595 | 1694 |
| pr15 | 4 | 1869 | 1958 | 2072 |

Kết quả đầy đủ: `results/bench_ils.csv` và `results/bench_memetic.csv`. Hai bảng trên được đo
với phiên bản memetic đầu tiên, trước các cải tiến tốc độ và 2-opt*.

### So với BKS trong tài liệu

BKS lấy từ Bảng 8 của Amarouche và cộng sự (2020): 57 cặp (instance, m) mà bài báo đó lập kỷ lục
mới, tức các trường hợp khó nhất của benchmark (`data/bks_amarouche2020.csv`). Chạy 55 giây,
5 seed (42, 123, 2026, 777, 999), 8 tiến trình song song trên máy 8 core (WSL); cả 285 nghiệm
hợp lệ theo quy ước KU Leuven.

| | Cordeau (37 cặp) | Solomon (20 cặp) |
|---|---|---|
| Nghiệm tốt nhất vượt BKS | 11 | 4 |
| Nghiệm tốt nhất bằng BKS | 13 | 13 |
| Nghiệm tốt nhất kém BKS | 13 | 3 |
| Số lần chạy đạt hoặc vượt BKS | 82/185 | 55/100 |
| Kém trung bình (nghiệm tốt nhất) | −0,01% | −0,01% |
| Kém trung bình (trung bình 5 seed) | 0,13% | 0,08% |
| Kém nhiều nhất (trung bình 5 seed) | 0,61% (pr15, m=4) | 0,23% (rc203, m=2) |
| Điểm theo công thức của đề, trên 5 seed | 99,84 | 99,91 |
| Nghiệm hợp lệ khi tính khoảng cách chính xác | 144/185 | 14/100 |

Điểm theo công thức của đề là trung bình của min(100, 100 × lợi ích / BKS) trên mọi lần chạy.

Các cặp có nghiệm vượt BKS:

| Cặp | BKS | Tốt nhất | Số seed vượt | Hợp lệ khi tính khoảng cách chính xác |
|---|---|---|---|---|
| pr10, m=4 | 1965 | 1971 | 4/5 | Không |
| pr19, m=3 | 1428 | 1433 | 4/5 | Có |
| pr14, m=4 | 1688 | 1693 | 3/5 | Không |
| pr19, m=4 | 1780 | 1785 | 3/5 | Có |
| pr13, m=4 | 1392 | 1396 | 3/5 | Có |
| pr20, m=4 | 2115 | 2119 | 2/5 | Không |
| pr10, m=3 | 1582 | 1586 | 1/5 | Không |
| pr19, m=2 | 1041 | 1042 | 3/5 | Có |
| pr08, m=4 | 1392 | 1393 | 2/5 | Có |
| pr14, m=3 | 1375 | 1376 | 2/5 | Có |
| pr13, m=2 | 845 | 846 | 1/5 | Có |
| r202, m=2 | 1353 | 1357 | 2/5 | Không |
| r205, m=2 | 1402 | 1403 | 1/5 | Không |
| rc202, m=2 | 1523 | 1524 | 1/5 | Không |
| rc207, m=2 | 1609 | 1610 | 1/5 | Không |

Mười sáu cặp còn kém BKS ở nghiệm tốt nhất, từ 1 đến 6 đơn vị; 13 trong số đó là Cordeau. Các lần đo
khác trong `results/` có nghiệm cao hơn cho vài cặp, ví dụ pr20 m=4 đạt 2135 và pr15 m=4 đạt 2098
(BKS 2085).

Amarouche và cộng sự dùng đúng quy ước của solver này: khoảng cách Euclid được cắt xuống còn 1 chữ
số thập phân với Solomon và 2 chữ số với Cordeau (mục 5.1 của bài báo: "rounded down to the first
decimal for Solomon's instances and to the second decimal for Cordeau's instances"). Vì vậy các giá
trị trên so sánh được trực tiếp với BKS 2020. Đã rà các bài trích dẫn bài báo này trên Semantic
Scholar (17 bài) và không thấy bài nào công bố giá trị cao hơn trên benchmark chuẩn; việc rà chỉ dựa
trên tóm tắt, nên chưa nhận các giá trị này là kỷ lục mới.

BKS trong Bảng 8 là giá trị tốt nhất MS-ILS tìm được qua toàn bộ thực nghiệm của bài báo, kể cả các
lần tinh chỉnh tham số và cấu hình chạy chậm, không phải kết quả của một lần chạy thông thường.
Để tham khảo, Bảng 3 của bài báo ghi MS-ILS kém BKS trung bình 0,18%–0,85% trên pr01–pr10 và
0,94%–1,29% trên pr11–pr20 (5 lần chạy, 13–59 giây trên Xeon X7542). Hai con số không so sánh trực
tiếp được: của họ tính trên toàn bộ nhóm instance, của solver này tính trên 57 cặp khó nhất và
trên máy khác.

Solver dừng theo thời gian thực, nên cùng một seed có thể cho kết quả khác nhau giữa các lần chạy,
tùy máy đang tải đến đâu. Ngay sau lần đo trên, cùng chương trình đó chạy lại với cùng 5 seed (xen kẽ với
cách ghép tuyến cũ, xem mục con về ghép tuyến) chỉ kém BKS trung bình 0,070% thay vì 0,113%, điểm 99,904 thay vì
99,866; chưa rõ nguyên nhân. Vì vậy chênh lệch dưới khoảng 0,05% giữa hai lần đo ở hai thời điểm khác nhau
không nói lên bản nào tốt hơn.

Kết quả đầy đủ: `results/bench_memetic_v8_vs_amarouche2020_5seeds.csv`, nghiệm ở
`results/solutions/bench_memetic_v8_vs_amarouche2020_5seeds/`; lần đo lại: `results/ablate_recheck57.csv` (`moi`).

### So với MS-ILS cài lại

`bin/msils --stop restart` chạy trên cùng 57 cặp, cùng 5 seed, cùng 55 giây và cùng 8 tiến trình
song song; cả 285 nghiệm hợp lệ.

| | Memetic | MS-ILS cài lại |
|---|---|---|
| Kém BKS trung bình (trung bình 5 seed), Cordeau | 0,13% | 1,23% |
| Kém BKS trung bình (trung bình 5 seed), Solomon | 0,08% | 0,25% |
| Kém BKS trung bình (nghiệm tốt nhất), Cordeau | −0,01% | 0,79% |
| Kém BKS trung bình (nghiệm tốt nhất), Solomon | −0,01% | 0,09% |
| Nghiệm tốt nhất vượt / bằng / kém BKS | 15 / 26 / 16 | 1 / 14 / 42 |
| Số lần chạy đạt hoặc vượt BKS | 137/285 | 31/285 |
| Kém nhiều nhất (trung bình 5 seed) | 0,61% (pr15, m=4) | 3,07% (pr20, m=4) |
| Điểm theo công thức của đề, Cordeau | 99,84 | 98,77 |
| Điểm theo công thức của đề, Solomon | 99,91 | 99,75 |

So từng cặp theo trung bình 5 seed, Memetic tốt hơn ở 54 cặp, bằng ở 1 và kém ở 2 (r209 và rc202, m=2). Theo nghiệm tốt
nhất, MS-ILS cài lại không hơn ở cặp nào.

Giới hạn của phép so này:

- Bản cài lại có thể yếu hơn bản gốc. Nó chậm hơn thời gian bài báo công bố (ví dụ r201 m=2 mất
  46 giây mới đạt tiêu chí dừng, trong khi bài báo ghi trung bình 31 giây cho nhóm r200 m=2 trên
  máy đời 2010), và không tái lập được các BKS Cordeau của Bảng 8.
- Không kiểm chứng được bản cài lại với Bảng 3 của bài báo, vì thiếu bảng BKS đầy đủ của 304 cặp.
- Ở 55 giây MS-ILS cài lại nhiều khả năng vẫn đang cải thiện (trung vị thời điểm tìm ra nghiệm
  tốt nhất là 40 giây).
- Cấu hình chậm của bài báo (`--iter-max 30 --iter-ils 10 --mem 100`) cho kết quả kém hơn cấu hình
  mặc định trên 16 cặp khó ở 30 giây (1,85% so với 1,72%), nên phép so dùng cấu hình mặc định.

Kết quả đầy đủ: `results/bench_msils_vs_amarouche2020_5seeds.csv`, nghiệm ở
`results/solutions/bench_msils_vs_amarouche2020_5seeds/`.

### Đóng góp của từng cải tiến

Phiên bản đầu (không có các tối ưu tốc độ bổ sung ở mục 4, không chạy theo pha, `T₀ = 0,3`) trên
cùng 57 cặp và cùng điều kiện: kém BKS trung bình 0,54% (Cordeau) và 0,20% (Solomon), điểm 99,46 và
99,79 (`results/bench_memetic_vs_amarouche2020_5seeds.csv`). Phiên bản đó có 4 cặp Solomon vượt BKS
(r202, r209, rc202, rc207 với m=2); phiên bản hiện tại vượt lại ở r202, rc202, rc207 và đạt bằng BKS
ở r209.

Đo từng bước trên 16 cặp khó nhất, 30 giây mỗi lần chạy:

| Phiên bản | Số seed | Kém BKS trung bình |
|---|---|---|
| Trước khi cải tiến | 3 | 1,01% |
| + tối ưu tốc độ (khoảng 3 lần số vòng lặp) | 3 | 0,88% |
| + chạy theo pha, pha gộp, phá mạnh 10% số vòng | 3 | 0,61% |
| (như trên) | 5 | 0,66% |
| + đánh giá lười khi chèn | 5 | 0,54% |
| + nhiệt độ đầu `T₀` từ 0,3 lên 1,0 | 5 | 0,41% |

Bước cuối, đặt hệ số nhiệt độ theo kích thước instance (mục 6), xuất phát từ quan sát là `T₀ = 1,0`
tốt cho Cordeau lớn nhưng làm nhiều instance nhỏ kẹt ở cùng một giá trị. Đo trên hai nhóm 16 cặp,
30 giây, 5 seed:

| Hệ số nhiệt độ | Nhóm Cordeau lớn | Nhóm Solomon và Cordeau nhỏ |
|---|---|---|
| 1,0 cố định | 0,41% | 0,26% |
| 0,3 cố định | 0,54% | 0,14% |
| Luân phiên 1,0 và 0,3 theo pha | 0,42% | 0,21% |
| Rút ngẫu nhiên 0,15; 0,4; 1,0 mỗi lần giáo dục | 0,46% | 0,14% |
| Tự chọn mức nhiệt theo kết quả gần đây | 0,48% | 0,15% |
| Theo kích thước instance (đang dùng) | 0,40% | 0,13% |

Trên đủ 57 cặp ở 55 giây, thay đổi này đưa Solomon từ 0,13% xuống 0,07% và từ 12 lên 19 cặp đạt hoặc
vượt BKS; Cordeau giữ nguyên 0,23% (kết quả trước đó: `results/bench_memetic_v2_vs_amarouche2020_5seeds.csv`).
Quy tắc được chọn trên 32 cặp nằm trong chính 57 cặp này, nên có thể hơi lạc quan với instance khác.

Sau đó thêm quy hoạch động trên tuyến (mục 7) và điều kiện chạy Replace trong vòng phá – dựng lại
(mục 6). Trên hai nhóm 16 cặp, hai thay đổi này không cho khác biệt rõ: các lần đo lặp lại của cùng
một cấu hình dao động khoảng ±0,07%. Trên đủ 57 cặp ở 55 giây thì khác biệt rõ ở Cordeau:

| | Trước | Sau |
|---|---|---|
| Kém BKS trung bình (trung bình 5 seed), Cordeau | 0,23% | 0,16% |
| Kém BKS trung bình (trung bình 5 seed), Solomon | 0,07% | 0,08% |
| Cặp có nghiệm tốt nhất vượt BKS | 8 | 17 |
| Số lần chạy đạt hoặc vượt BKS | 122/285 | 134/285 |

So từng cặp theo trung bình 5 seed, bản sau tốt hơn ở 34 cặp và kém ở 12. Hai thay đổi được đo chung,
chưa tách riêng đóng góp của từng cái. Trên Solomon, quy hoạch động tốn thời gian hơn vì tuyến dài,
và số lần chạy đạt BKS giảm từ 65 xuống 54 trên 100.

Ba vòng tiếp theo, mỗi vòng đo trên đủ 57 cặp × 5 seed × 55 giây:

| Phiên bản | Cordeau | Solomon | Tất cả | Số lần chạy đạt hoặc vượt BKS | File kết quả |
|---|---|---|---|---|---|
| Trước ba vòng | 0,155% | 0,076% | 0,127% | 134/285 | `bench_memetic_v4_…` |
| Vòng 1: lõi quy hoạch động nhanh hơn, gọi cả trong tìm kiếm cục bộ | 0,105% | 0,053% | 0,087% | 151/285 | `bench_memetic_v5_…` |
| Vòng 2: lấy khách của tuyến khác | 0,084% | 0,044% | 0,070% | 149/285 | `bench_memetic_v6_…` |
| Vòng 3: phá mạnh ở 30% số vòng thay vì 10% (không giữ) | 0,092% | 0,032% | 0,071% | 161/285 | `bench_memetic_v7_…` |

Các cột phần trăm là mức kém BKS trung bình trên 5 seed. Bốn phiên bản được đo ở bốn thời điểm khác
nhau, không xen kẽ, nên các chênh lệch cỡ này có thể chỉ do điều kiện máy. Vòng 1 có chênh lệch lớn nhất. Vòng 2 chỉ hơn
vòng 1 ở 27 cặp và kém ở 20, nên bằng chứng yếu. Vòng 3 không đổi mức trung bình chung nên mặc định
vẫn là 10%; chạy lại cấu hình đó bằng biến môi trường `BIGP=0.3`.

Những gì đã thử trong ba vòng mà không có tác dụng: cắt tỉa vị trí chèn theo hộp bao của tuyến (không
nhanh hơn), quy hoạch động xấp xỉ có giới hạn số nhãn (tỉ lệ cải thiện tụt từ 45% xuống 3%), gọi quy
hoạch động dày hơn hoặc với 28 ứng viên (số lần cải thiện không tăng), đặt ứng viên có nhiễu (không
tăng). Trên pr05 và pr06 với m=4, đổi nhịp khởi động lại, số vòng giáo dục, kích thước quần thể và
nhiệt độ đều cho kết quả trong cùng một khoảng hẹp.

Các thử nghiệm không cải thiện: `T₀` = 1,5; 2; 3 (0,53%; 0,66%; 0,74%), 800 vòng giáo dục (0,62%),
bỏ pha gộp, dùng chung kho tuyến giữa các pha, bỏ phá mạnh (chênh lệch trong mức nhiễu giữa các
seed).

### Ghép tuyến với cận Lagrange

Các phép so dưới đây dùng `tools/ablate.py`: mọi cấu hình chạy xen kẽ trên cùng instance và cùng seed, kiểm
định Wilcoxon dấu hạng hai phía theo cặp (instance, m).

**Chọn cấu hình** trên 16 cặp nằm ngoài 57 cặp kiểm tra: 8 cặp chuẩn và 8 instance lớn (400, 800 khách) tự
sinh bằng `tools/gen_large.py`, không phải benchmark đã công bố. 4 seed, 30 giây; mức kém tính so với nghiệm
tốt nhất trong mọi cấu hình của lần đo:

| Cấu hình | 8 cặp chuẩn | 8 instance lớn | Tất cả | Thắng/hòa/thua | p |
|---|---|---|---|---|---|
| Cận cũ, mỗi 10 thế hệ | 0,427% | 1,191% | 0,809% | | |
| Cận cũ, mỗi 3 thế hệ | 0,408% | 1,105% | 0,756% | 10/1/5 | 0,164 |
| Cận Lagrange, mỗi 3 thế hệ (đang dùng) | 0,387% | 0,550% | 0,468% | 13/1/2 | 0,002 |

Ở lần đo trước đó với seed khác, tắt hẳn bước ghép tuyến cũ không kém hơn rõ rệt so với để nguyên (0,857%
so với 0,841%, p = 0,755), tức bản cũ của bước này gần như không đóng góp.

**Kiểm tra** trên 57 cặp, 55 giây, cấu hình chốt trước khi chạy. Lần 1 dùng seed 101–105, lần 2 dùng seed 42, 123,
2026, 777, 999; số trong bảng là cận cũ mỗi 10 thế hệ → cận Lagrange mỗi 3 thế hệ:

| | Lần 1 | Lần 2 | Gộp 10 seed |
|---|---|---|---|
| Kém BKS trung bình, tất cả | 0,086% → 0,063% | 0,078% → 0,070% | 0,082% → 0,066% |
| Cordeau (37 cặp) | 0,118% → 0,075% | 0,099% → 0,087% | 0,108% → 0,081% |
| Solomon (20 cặp) | 0,028% → 0,041% | 0,039% → 0,037% | 0,033% → 0,039% |
| Số lần chạy đạt hoặc vượt BKS | 158 → 163 / 285 | 155 → 158 / 285 | 313 → 321 / 570 |
| Điểm theo công thức của đề | 99,894 → 99,913 | 99,894 → 99,904 | 99,894 → 99,909 |
| Số cặp tốt hơn / bằng / kém | 26 / 17 / 14 | 27 / 13 / 17 | 24 / 12 / 21 |
| p | 0,039 | 0,193 | 0,236 |

**Chưa chứng minh được cận Lagrange tốt hơn trên 57 cặp này.** Lần 1 đạt p < 0,05 nhưng lần 2 thì không, và quy
tắc chốt trước khi có số liệu lần 2 là xét kết quả gộp. Mức trung bình nghiêng về bản mới ở cả hai lần, chủ yếu nhờ
Cordeau (gộp: 19 cặp tốt hơn, 10 kém, p = 0,023), nhưng phép tách nhóm này được xem sau khi có kết quả nên chỉ là
gợi ý. Cận Lagrange vẫn là mặc định vì không thấy kém hơn và có lợi trong phép chọn cấu hình ở trên, nơi chênh lệch
tập trung ở 8 instance lớn tự sinh. File kết quả: `results/ablate_price2.csv` (`base`, `base3`, `lag3`),
`results/ablate_holdout57.csv` (`base`, `lag3`) và `results/ablate_recheck57.csv` (`cu`, `moi`).

**Đã thử nhưng không giữ** (mã đã bỏ, số liệu còn trong `results/`):

- *Sinh tuyến mới bằng quy hoạch động theo giá đối ngẫu* (`cg3` trong `ablate_holdout57.csv`): 0,085% trên
  57 cặp, kém bản đang dùng ở 27 cặp và hơn ở 14.
- *Quy hoạch động với giá biên*: tính thiệt hại của tuyến cũ và lợi ích của tuyến nhận cho từng khách rồi
  đưa vào hàm mục tiêu. 84% số nước đi được dự đoán là có lợi thành công (chỉ tính thiệt hại), so với 3%
  khi không tính giá, nhưng nghiệm cuối không tốt hơn: 0,139%–0,145% so với 0,129% trên 24 cặp
  (`ablate_dev1.csv`), và không khác biệt rõ trên 8 instance lớn (`ablate_xl1.csv`).

Trong hai phép đo sau cùng này, tắt nước đi lấy khách của tuyến khác (mục 7) cũng không cho kết quả kém
hơn một cách có ý nghĩa (p = 0,124 và p = 1,0), nên đóng góp của nước đi đó chưa được chứng minh.

## 13. Build và chạy

Cần trình biên dịch C++17 và `make`; `tools/` cần Python 3 (chỉ dùng thư viện chuẩn).

```
make
```

```
bin/memetic <instance> -m <số xe> [--seed S] [--time giây] [--out file] [--log file.csv]
            [--decimals auto|exact|K] [--pop P] [--edu N]
bin/ils     <instance> -m <số xe> [--seed S] [--time giây] [--out file] [--log file.csv]
            [--decimals auto|exact|K] [--no-improve N]
bin/msils   <instance> -m <số xe> [--seed S] [--time giây] [--out file] [--log file.csv]
            [--decimals auto|exact|K] [--stop paper|restart]
            [--iter-max 2] [--iter-ils 4] [--mem 80] [--iter-init 1000]
bin/checker <instance> <solution> -m <số xe> [--decimals auto|exact|K]
```

| Tham số | Mặc định | Ý nghĩa |
|---|---|---|
| `-m` | bắt buộc | Số xe (file dữ liệu không chứa giá trị này). |
| `--seed` | 42 | Hạt giống ngẫu nhiên. |
| `--time` | 55 | Giới hạn thời gian, tính bằng giây. |
| `--out` | (stdout) | File nghiệm, được ghi lại mỗi khi có nghiệm tốt hơn. |
| `--log` | (không) | CSV `time_s,profit` để vẽ biểu đồ hội tụ. |
| `--decimals` | `auto` | Số chữ số thập phân giữ lại khi cắt khoảng cách. `auto`: 2 cho file tên bắt đầu bằng `p`, 1 cho các file khác; `exact`: không cắt. |
| `--pop` | 8 | Kích thước quần thể. |
| `--edu` | 400 | Số vòng phá – dựng lại cho mỗi cá thể con. |

Ví dụ:

```
bin/memetic data/r101.txt -m 1 --seed 42 --out sol.txt --log conv.csv
bin/checker data/r101.txt sol.txt -m 1
```

File nghiệm theo định dạng của đề, mỗi tuyến một dòng, không ghi depot và không ghi tuyến rỗng:

```
Route 1: 3 8 12 6
Route 2: 5 9 2
```

`bin/checker` in `VALID profit=...` và trả mã thoát 0 nếu nghiệm hợp lệ; in `INVALID: lý do` và
trả mã thoát 1 nếu không.

Chạy benchmark nhiều instance (kết quả ghi vào `results/bench_<solver>.csv`):

```
python3 tools/bench.py --solver memetic --time 55 --seeds 42,123,2026,777,999 --m 1,2,3,4 --jobs 6 c101 r101 pr01
```

Chạy mọi cặp (instance, m) trong một bảng BKS:

```
python3 tools/bench.py --from-ref --ref data/bks_amarouche2020.csv --seeds 42,123,2026,777,999 \
    --time 55 --jobs 8 --out results/bench_memetic_vs_amarouche2020_5seeds.csv
```

Nghiệm được lưu ở `results/solutions/<tên file --out>/<instance>_m<m>_s<seed>.txt`; đổi chỗ lưu bằng
`--sol-dir`. Cột `valid_exact` cho biết nghiệm còn hợp lệ không khi tính khoảng cách chính xác
(`checker --decimals exact`). Khi chạy nhiều seed, script in thêm bảng tóm tắt theo từng cặp: tốt
nhất, trung bình, tệ nhất, khoảng cách tới BKS và số seed vượt BKS.

So sánh nhiều cấu hình của `bin/memetic` trên cùng instance và seed; mỗi cấu hình là `tên:BIẾN=giá_trị,…`
với các biến môi trường của solver:

```
python3 tools/ablate.py --configs "cu:LAGPACK=0,PACK=10;moi:" --from-ref data/bks_amarouche2020.csv \
    --seeds 101,102,103,104,105 --time 55 --jobs 8 --out results/ablate.csv
```

## 14. Dữ liệu

`data/` chứa 105 instance tải từ trang KU Leuven (https://www.mech.kuleuven.be/en/mim/op):

- Solomon 100 khách: `c1*`, `r1*`, `rc1*`, `c2*`, `r2*`, `rc2*`;
- Solomon 50 khách: `50_*`;
- Cordeau: `pr01`–`pr20`.

Định dạng: hai dòng tiêu đề, sau đó mỗi đỉnh một dòng `i x y d S f a list O C`. Đỉnh 0 là depot
và `Tmax` là giờ đóng của depot.

Ngoài ra:

- `data/reference_kuleuven_2010.csv`: giá trị tham chiếu năm 2010 cho `m` = 1..4.
- `data/xl_*.txt`: 8 instance lớn tự sinh bằng `tools/gen_large.py`, không phải benchmark.
- `data/synthetic_test100.txt`: dữ liệu tự sinh bằng `tools/gen_instance.py`, không phải benchmark.

## 15. Hạn chế và việc còn lại

- Mới so với BKS của 57 cặp (2020) và 50 cặp (2017); chưa có bảng BKS đầy đủ cho cả benchmark.
- Trên Cordeau với m = 3, 4, trung bình 5 seed còn kém BKS tới 0,61%; trên các instance lớn nhất
  mỗi lần chạy chỉ kịp 1–2 pha.
- Chưa chạy lại toàn bộ 304 cặp của benchmark chuẩn, nên chưa có so sánh theo từng nhóm instance
  với Bảng 3 của Amarouche và cộng sự (2020).
- Memetic chưa có không gian giant tour và thủ tục split như MS-ILS; phép so với MS-ILS dựa trên
  bản cài lại, không phải mã của tác giả.
- Solver dừng theo thời gian thực nên kết quả không lặp lại đúng được với cùng seed.
- Các nghiệm Solomon vượt BKS chỉ hợp lệ khi cắt khoảng cách còn 1 chữ số thập phân. Đây là quy ước
  của benchmark và của Amarouche và cộng sự (2020); đề bài cũng dùng quy ước này (giảng viên đã xác nhận).
- Tham số (kích thước quần thể, số vòng giáo dục, nhiệt độ, tần suất ghép tuyến) chưa được
  tinh chỉnh.
- Mới có ablation cho bước ghép tuyến và nước đi lấy khách của tuyến khác, chưa có cho các thành phần
  còn lại; chưa vẽ biểu đồ hội tụ.
- Chưa cài Swap giữa các tuyến trong Memetic.

## 16. Tài liệu tham khảo

- P. Vansteenwegen, W. Souffriau, G. Vanden Berghe, D. Van Oudheusden (2009). Iterated local
  search for the team orienteering problem with time windows. *Computers & Operations Research*.
- Q. Hu, A. Lim (2014). An iterative three-component heuristic for the team orienteering problem
  with time windows. *European Journal of Operational Research*.
- A. Gunawan, H. C. Lau, P. Vansteenwegen, K. Lu (2017). Well-tuned algorithms for the Team
  Orienteering Problem with Time Windows. *Journal of the Operational Research Society*.
- Y. Amarouche, R. N. Guibadj, E. Chaalal, A. Moukrim (2020). Effective neighborhood search with
  optimal splitting and adaptive memory for the team orienteering problem with time windows.
  *Computers & Operations Research* 123, 105039.
- KU Leuven, The Orienteering Problem: Test Instances. https://www.mech.kuleuven.be/en/mim/op
