# 灵昇服务器：592 核混合精度测试

本目录是 **灵昇 HPC 上的最终测试入口**。编译 ITK、跑混精计时都必须在灵昇完成；登录节点只负责准备环境与 `dsub` 提交。计时以计算节点 **592 核** 作业为准。

- 分支：[`lingsheng-592-qualified`](https://github.com/yyq0210/ITK_ECNU/tree/lingsheng-592-qualified)
- 改源码 ITK 5.4.0：[`lingsheng-itk-5.4-592`](https://github.com/yyq0210/ITK_ECNU/tree/lingsheng-itk-5.4-592)
- **双标送测口径：355 个函数**（`qualified_mix100_355.tsv`）
- **误差达标复测口径：437 个函数**（`qualified_err_ok.tsv` / `qualified_err_ok_437.tsv`）——在 mixable100 的 468 个可混精函数中，凡可判定且 `max_abs < 1e-5` 全部纳入（含原双标 355 + 误差过但加速比未过的 82）

不要用鲲鹏脚本当本分支验收流程。不要在登录节点直接跑计算节点脚本。

## 合格标准与当前送测名单

**双标**须**同时**满足：

1. 可判定的 `max_abs < 1e-5`（套件里只打到 4 位小数的 `0.0000` 不算）
2. `speedup = double_ms / float_ms > 1`（图像 float 存储 vs 图像 double 存储）

**误差达标名单**只要求第 1 条。

| 口径 | 数量 | 说明 |
| --- | ---: | --- |
| **误差达标复测** | **437** | mixable100×100 中误差达标全集；入口 `bash submit_err_ok.sh`；名单 `qualified_err_ok.tsv` |
| **双标送测** | **355** | mixable100 双标 343 + Hausdorff float 累加净增 12；入口 `bash submit_mix100_355.sh` |
| 基线 343 | 343 | 作业 1960127（`qualified_mix100_343.*` / `submit_mix100_343.sh`，备查） |
| **全量重测（剔除整数型/两边同型）** | **426** | 原 mixable100 可跑 468，去掉 42 个不是 float 对 double 的函数；名单 `mixable_candidates.tsv` |

全表 584 行见 `mixed_precision_lingsheng592.csv`（471 已测混精，113 不能做）。盘点说明见 `interface_status_584.md`。

### 整数型函数（不进入 float/double 重测）

`integer_functions.tsv` 共 **42** 个，已从 `mixable_candidates.tsv` 剔除。计时标签写成 float / double，两边实际不是 `Image<float>` 对 `Image<double>`。

| 标记 | 数量 | 含义 |
| --- | ---: | --- |
| 整数型 | 34 | 两边都是 `unsigned char` / `unsigned short` 或整数标签图，输入也是同一张整数图 |
| 两边同型 | 8 | 两边调用同一实现（都是 double 网格、都是 float RGB，或同一个函数） |

这 42 个里，19 个曾写在双标 355、42 个曾写在误差达标 437。那两份名单保留为当时的测量记录。当前全量重测只跑 426，不再把这 42 个算进 float 对 double 的加速比。

历史多轮浮动结果（作业 1859213，五轮、内层约 1～3 次）见文末「历史口径」；**新验收以 355 为准**。

## 其他使用者：推荐测试流程

目标：在灵昇上复测 **误差达标 437**（推荐）或 **双标 355**。

### 0. 前置

- 账号能登录灵昇，并已加载 Donau 客户端（`dsub` / `djob`）
- 队列：`q_hpcapp`；单作业申请 `cpu=592`
- 不要把 SSH 密码写进仓库或脚本
- `run_err_ok.sh` / `run_mix100_355.sh` 会**固定**读各自名单（不要被 `env.sh` 里历史 `qualified_functions.tsv`≈300 覆盖；自定义名单用 `QUALIFIED_OVERRIDE=`）

### 1. 取代码

```bash
cd /home/share/nsls_yyq/yyq/ITK_ECNU   # 或你的克隆路径，并改 env.sh 里的 YYQ/ROOT
git fetch origin
git checkout lingsheng-592-qualified
git pull --ff-only origin lingsheng-592-qualified
cd lingsheng592
```

若目录不是 git 仓库，从 GitHub 同步本目录文件即可，重点保证存在：

- `qualified_err_ok.tsv`（437）与/或 `qualified_mix100_355.tsv`（355）
- `run_err_ok.sh` / `submit_err_ok.sh`（误差达标）
- `run_mix100_355.sh` / `submit_mix100_355.sh`（双标）
- `env.sh`（按本机路径改 `YYQ` / `ROOT`）
- `prepare_final.sh`、`compile_itk.sh`、`compile_benches.sh`
- `patches/` 与 `apply_layout_patches.py`（Hough、Anchor、测地、形态学分水岭；编译时写入安装树）
- 名单：`mixable_candidates.tsv`（426）、`qualified_err_ok.tsv`（437）、`qualified_mix100_355.tsv`（355）

### 2. 确认数据与安装树

默认主图：

```text
$ROOT/test/data/BrainProtonDensity1024.png
```

缺图时在仓库根目录：

```bash
python3 test/scripts/prepare_data.py
```

同目录另有 `BrainProtonDensity1024_fixed.png` / `_moving.png`（配准套件单独跑时用）。Hough / 细化等用 bench 内 64×64 合成图；网格、路径等运行时造数。

确认 ITK 安装与源码包（`compile_itk.sh` 在现成安装树匹配时会直接退出）：

- 安装树：`$YYQ/ITK-5.4.0-static/install`
- **推荐源码包**：仓库 `release/ITK-5.4.0-Huawei-Kunpeng.tar.gz`（混精改动已烘焙进源码；编译时打开 `-DITK_USE_FLOAT_ACCUMULATION_FOR_FLOAT_PIXELS=ON`）
- 也可把该包拷到 `$YYQ/ITK-5.4.0-Huawei-Kunpeng.tar.gz`
- 旧版上游包 `$YYQ/InsightToolkit-5.4.0.tar.gz` 仍可用：`compile_itk.sh` 会回退调用 `apply_float_accum.py`

### 3. 登录节点准备（只做一次或库/脚本变更后）

```bash
cd .../lingsheng592
bash prepare_final.sh
```

这一条会做三件事：生成 `pinpreload.so`，编译或刷新 ITK（已装好则只刷新头文件），再编译全部 `precision_*_bench`。布局补丁在 `compile_itk.sh` 和 `compile_benches.sh` 里都会写入 `$ITK_INC`。`remain` 和 `fill_missing` 的目标文件会删掉重编，否则 `-isystem` 头文件改了也不会进二进制。

拆开跑也可以：

```bash
bash build_pinpreload.sh
bash compile_itk.sh
bash compile_benches.sh
```

约束：

- CMake 只用 `/usr/bin/cmake`
- 链接用 `$YYQ/ld-gold`，不要乱加 `-static-libstdc++`
- 线程默认 592；绑核列表在 `env.sh` 的 `COMPUTE_CPUS`
- 强制重编：`ITK_FORCE_REBUILD=1 bash compile_itk.sh`

### 4. 提交

#### 4a. 误差达标 437（推荐，含未加速项）

```bash
bash submit_err_ok.sh
RUNS=100 bash submit_err_ok.sh
RESULTS="$PWD/results/my_err_ok" bash submit_err_ok.sh
RUNS=100 RESULTS="$PWD/results/errok_r100" bash submit_err_ok.sh
```

- 作业名：`itk-errok`
- 默认结果：`results/err_ok_<时间戳>/`
- 名单：`qualified_err_ok.tsv`（437 = mixable100 误差达标全集）

#### 4b. 双标 355（正式双标送测复测）

```bash
# 默认：RUNS=1，结果写到 results/mix100_355_<时间戳>/
bash submit_mix100_355.sh

# 指定内层次数（与当年筛选用法一致用 100）
RUNS=100 bash submit_mix100_355.sh

# 指定结果写入目录（绝对路径更稳妥）
RESULTS="$PWD/results/my_run_355" bash submit_mix100_355.sh

# 次数 + 结果目录一起指定
RUNS=100 RESULTS="$PWD/results/mix355_r100" bash submit_mix100_355.sh
```

#### 跑多次（内层重复计时）

`RUNS` = 每个函数 float / double **各自**重复执行并取平均的次数。同一次作业仍会同时产出加速比与误差。

- 默认 `RUNS=1` 只做快速复测；**当年正式筛 343/355 口径时是 `RUNS=100`**
- `RUNS=100` 墙钟很长（可达一天量级），作业时限已按 12h 上限提交；若超时需再提或加大 `-T`
- 全量可混精重测 **426** 个（原 468 去掉整数型/两边同型 42 个）、固定一轮×100，用另一入口：`bash submit_mixable_100.sh`（默认即 `RUNS=100`）。丢掉前若干次用 `ITK_BENCH_WARMUP`（`RUNS=100` 且 `ITK_BENCH_WARMUP=10` 时只平均后 90 次）

#### 指定结果写入目录

环境变量 **`RESULTS`** 控制正式结果落盘路径（`measurements.csv` / `summary.txt` / `logs/`）：

- 未设置时：默认 `$HERE/results/mix100_355_<时间戳>/`
- 设置后：全部写入你指定的目录（提交脚本会 `mkdir -p`）
- Donau 作业 stdout/stderr 仍固定写到 `results/mix100_355.out` / `.err`（与 `RESULTS` 无关）

- 作业名：`itk-mix355`
- 结果目录：见上（默认时间戳目录，或 `RESULTS`）
  - `measurements.csv`：每个函数的 float/double 时间、加速比、max_abs
  - `summary.txt`：`qualify_err_and_faster=...`
  - `logs/`：各 bench 日志
- 提交日志：`results/mix100_355.out` / `mix100_355.err`

### 5. 看作业与结果

```bash
djob                 # 或 djob -J <作业号>
# 成功后（默认目录）：
ls results/mix100_355_*/
cat results/mix100_355_*/summary.txt
head results/mix100_355_*/measurements.csv

# 若提交时设了 RESULTS，直接看该目录：
# cat "$RESULTS/summary.txt"
# head "$RESULTS/measurements.csv"
```

判断是否仍双标合格：与当初相同——`max_abs < 1e-5` 且 `speedup > 1`（套件不可判定的 `0.0000` 不计入）。

### 6. 不要做的事

- 不要在登录节点跑 `run_mix100_355.sh` / `run_qualified.sh`（会检查 `nproc --all >= 600`）
- 不要用 `dsub -I` 做长任务（CLI 断开作业就死）
- 不要对 `/opt`、`/home/share` 做全盘 `find`
- 不要堆多个 592 核作业；排除节点 `cn22976`、`cn23018` 已写在 submit 脚本里

## 灵昇环境速查

| 项 | 值 |
| --- | --- |
| 参考代码路径 | `/home/share/nsls_yyq/yyq/ITK_ECNU` |
| 本目录 | `.../ITK_ECNU/lingsheng592` |
| 调度 | Donau：`dsub` / `djob` / `dqueue` / `dkill`（不是 Slurm） |
| 队列 | `q_hpcapp`，`cpu=592` |
| CMake | `/usr/bin/cmake`（3.22） |
| 绑核 | `pinpreload` + `COMPUTE_CPUS`（避开每 NUMA 管家核） |

计算核（592 = 16×37）：`0-36,38-74,76-112,114-150,152-188,190-226,228-264,266-302,304-340,342-378,380-416,418-454,456-492,494-530,532-568,570-606`。

## 已核对有收益的布局改动

比较和投票规则没换。补丁在 `patches/`，由 `prepare_final.sh` 写进安装树。592 核、5 次平均的核对见 `results_layout_592.md`。历史 426 CSV 和 355 名单不改。

这 8 个函数已经在全表名单里：426（`submit_mixable_100.sh`）和误差达标 437（`submit_err_ok.sh`）都会跑到它们。形态学分水岭本来就在双标 355 里。Hough、四个 Anchor、两个测地原先加速比不到 1，所以不在 355 里；5 次核对里已经大于 1，要并进双标名单需要再按 355 的 100 次口径重测，这里没有改那份名单。

只想单独看这 8 个、不跑全表：

```bash
bash submit_layout_speedup.sh
```

默认 `RUNS=5`。全表仍是上面的三个 submit。

## 继续优化：误差够但不加速

相对原 343，曾有 **94** 个误差已 `<1e-5` 但 `speedup ≤ 1`（见 `optimize_err_ok_slow_94.md`）。

- 第一波（opt94，不改库）：噪声翻过线 19 个——**不纳入送测**。
- 第二波（Hausdorff float 累加，作业 2026986）：该波双标 13 个；净增 **12** 已并入当前 **355**（`HausdorffDistanceImageFilter` 本就在 343）。脚本：`deploy_hausdorff_accum.py` / `merge_hausdorff_qualify.py`。
- 仍 slow 约 64，可继续针对性优化。

## 可选：复现 / 扩测（非日常送测）

全量重测名单（426，已去掉整数型/两边同型）再跑一轮×100 次（耗时长，墙钟可到数十小时）：

```bash
bash submit_mixable_100.sh
```

旧版「误差已 &lt;1e-5」多轮浮动统计：

```bash
bash submit_err_ok_repeat.sh    # 默认 REPEATS=5
```

旧版上界 300 / 343 名单复测（已被 355 主口径替代，仅兼容）：

```bash
bash submit_mix100_343.sh       # 读 qualified_mix100_343.tsv
bash submit_592.sh              # 读 qualified_functions.tsv（历史上界 300）
```

## 历史口径（备查，非当前送测）

作业 **1859213**（五轮，内层约 1～3 次）曾报：

| 项 | 值 |
| --- | --- |
| 各轮合格数 | 300, 280, 286, 284, 281 |
| 浮动区间 | [280, 300] |
| 每轮都合格 | 217（`stable_every_round_217.md`） |
| 当时上界送测 | 300（`qualified_functions.tsv`） |
| mixable100 双标 | 343（`qualified_mix100_343.*`） |

当前库打开 float 像素累加（含 Hausdorff）。Bilateral 等误差不够或 float 不快的不在 355 里。`CurvatureRegistrationFilter` 仍缺 FFTW。

## 脚本一览

| 文件 | 作用 |
| --- | --- |
| `env.sh` | 路径与线程；换机器只改这里 |
| `build_pinpreload.sh` / `pinpreload.c` | 每线程绑到 592 计算核 |
| `prepare_final.sh` | 登录节点一条命令：绑核库 + ITK + 全部 bench |
| `compile_itk.sh` | 编译安装混精 ITK，并写入布局头文件 |
| `apply_float_accum.py` / `bake_release_itk.py` | 旧包回退补丁；维护 `release/ITK-5.4.0-Huawei-Kunpeng.tar.gz` |
| `compile_benches.sh` / `apply_bench_filter.py` | 编译全部 bench；套件可读 `ITK_BENCH_ONLY_FILE` |
| `apply_layout_patches.py` / `patches/` | Hough、Anchor、测地、重建、形态学分水岭头文件 |
| `layout_speedup_ops.tsv` / `submit_layout_speedup.sh` | 可选：只跑这 8 个，不替代全表 |
| `results_layout_592.md` | 这 8 个函数的 592 核 5 次核对 |
| **`qualified_err_ok.tsv` / `qualified_err_ok_437.*`** | **误差达标 437（mixable100 全集）** |
| **`run_err_ok.sh` / `submit_err_ok.sh`** | **复测误差达标 437（推荐）** |
| **`qualified_mix100_355.tsv` / `.md`** | **双标送测 355** |
| **`run_mix100_355.sh` / `submit_mix100_355.sh`** | **只测双标 355** |
| `build_err_ok_list.py` | 从 mixable100 measurements 重建 437 名单 |
| `merge_hausdorff_qualify.py` | 343 + Hausdorff 波净增 → 355 |
| `qualified_mix100_343.tsv` / `.md` | 基线 343（备查） |
| `run_mix100_343.sh` / `submit_mix100_343.sh` | 只测 343（备查） |
| `mixable_candidates.tsv` | 全量重测 426（原 468 去掉整数型/两边同型） |
| `integer_functions.tsv` | 剔除的 42 个：34 个整数型，8 个两边同型 |
| `run_mixable_100.sh` / `submit_mixable_100.sh` | 全量 426，一轮×100；`ITK_BENCH_WARMUP` 丢掉前 N 次 |
| `qualified_functions.tsv` | 历史上界 300 |
| `run_qualified.sh` / `submit_592.sh` | 历史 300 复测 |
| `stable_every_round_217.*` | 历史五轮交集 217 |
| `mixed_precision_lingsheng592.csv` / `interface_status_584.md` | 584 接口盘点 |

355 名单各 bench 数量：`fill_missing` 206，`remain` 67，`extra35` 28，`metric` 14，`levelset` 14，`cat3` 9，`path_mesh` 8，`remainder_instantiable` 4，`fail_retry` 2，`four_retry` 2，`pipeline` 1。
