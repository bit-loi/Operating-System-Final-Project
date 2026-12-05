# Operating-System
## Intro
Projek ini untuk mensimulasikan
- Traditional Round Robin (tidak melakukaan CPU Utilization)
- Dynamic Round Robin (melakukan CPU Utilization)

maksudnya CPU Utilization adalah Round Robin sekarang memperhatikan CPU yang dipakai oleh suatu **Process**,
seperti yang soal minta:

"Once the quantum expires, obtain the CPU usage and increase or decrease the quantum for the next process based on the CPU
usage as follows:

* CPU usage < 40%, increase quantum by 20% (this is low CPU utilization)

* CPU usage between 40-80%, this is acceptable and the quantum remains the same

* CPU usage > 80%, decrease the quantum by 20% because the CPU utilization is high"

<br>

Jadi nilai **quantum** berubah tergantung dari tingka CPU yang dipakai, misal soal ini!
| Process | Arrival Time | Burst Time | Type      | CPU Usage |
| :-----: | :----------: | :--------: | :-------: | :-------: |
| P1      | 0 ms         | 300 ms     | CPU-bound | 30%       |
| P2      | 0 ms         | 200 ms     | CPU-bound | 60%       |
| P3      | 0 ms         | 100 ms     | CPU-bound | 90%       |

<br><br>
Jawabannya adalah sebagai berikut:
| Round | Process | Previous Quantum | CPU Usage | Adjustment | New Quantum | Remaining Burst | Detik | In Line |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| 1 | P1 | 100 | 30% | Increase q | 120 | 200 | 0 | P2, P3, P1 |
| 2 | P2 | 120 | 60% | Acceptable | 120 | 80 | 100 | P3, P1, P2 |
| 3 | P3 | 120 | 90% | Decrease q | 96 | 0 | 220 | P1, P2 |
| 4 | P1 | 96 | 30% | Increase q | 115.2 | 104 | 320 | P2, P1 |
| 5 | P2 | 115.2 | 60% | Acceptable | 115.2 | 0 | 416 | P1 |
| 6 | P1 | 115.2 | 30% | Increase q | 138.24 | 0 | 496 | - |

<br>

Cara ngejawabnya hampir sama dengan RR Tradisional (yang di UTS), namun bedanya nilai **quantum** berubah tergantung dari **CPU Usage**. Perhatikan di Round 1, nilai **quantum** berubah jadi 120. Kenapa?, karena **CPU Utilization** dia 30%, dimana aturannya "*CPU usage < 40%, increase quantum by 20% (this is low CPU utilization)*". Jadi dia 100 + (20%*100) = 120.

Jika:
* **CPU usage < 40% (q = quantumnya)**: q_new = q + (20%*q)
* **CPU usage between 40-80%**: q_new = q
* **CPU usage > 80%**: q_new = q - (20%*q)
<br>

ini ada link sheet untuk lihat perhitungan RR Tradisional dengan Dynamic: https://docs.google.com/spreadsheets/d/10hoJCl_YfCbzBsMPM3C_EX7Vj3bvDmodg6lU_6U1th0/edit?usp=sharing


<br>

## Cara Pakai
Cara pakai app ini adalah sebagai berikut (ini contohnya):
<br>

**python scheduler.py --quantum 100 --utils 60 --proc P1=300 --proc P2=200 --proc P3=100**
<br>

Penjelasan:
* **python scheduler.py**: masukin filenya
* **--quantum 100**: masukin nilai quantumnya
* **--proc**: ini untuk membuat **Process**, jadi "--proc P1=300" berarti P1 memiliki burst time 300 
* **--proc P3=100,60/50**: ini maksudnya kalau pakai I/O Bound, jadi kalau I/O Bound ini si CPU dipakai oleh prosess lain daripada dia nunggu suatu prosess yang belum selesai. Tidak bisa ada dua CPU Bound (100 & 60) jika tidak ada satu I/O Bound (50)

<br>

## Kedepannya
Masih ada yang perlu diperbaiki kayak:
* belum bisa add Arrival Time
* apakah sesuai yang diminta (mingdep nanti kita tanya)

setelah dicek lalu sudah benar, kita lanjut ke pembuatan vidio
