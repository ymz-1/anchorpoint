# AnchorPoint SDK 架构文档

**版本：** 1.1.1.1  
**平台：** Windows（C++20 / MSVC）  
**文档语言：** 中文为主，API 与字段保留英文

---

## 1. 架构概述

AnchorPoint SDK 采用 **分层模块化** 设计，对外暴露稳定的 C ABI，内部使用 C++20 实现。核心设计原则：

- **Persist-first（离线优先）：** 事件先加密写入 SQLite，再异步批量上报
- **Strand 串行化：** 所有 DB 与上报操作在 `report_strand` 上顺序执行，保证线程安全
- **Pimpl 隔离：** 核心类（`AnchorReport`、`AnchorDb`）隐藏实现细节，便于演进

---

## 2. 系统上下文

```mermaid
flowchart LR
    App["Host Application"] -->|C API| SDK["AnchorPoint SDK"]
    SDK -->|HTTP POST| Server["Analytics Server"]
    SDK --> SQLite["SQLite anchor.db"]
    SDK --> Registry["Windows Registry device_id"]
    SDK --> LogFile["anchor.log"]
```

**外部依赖：**

| 外部系统 | 交互方式 | 说明 |
|----------|----------|------|
| Host Application | C ABI 调用 | 集成方应用 |
| Analytics Server | HTTP POST | 自建埋点接收服务 |
| SQLite 文件 | 本地读写 | `{work_dir}/anchor/anchor.db` |
| Windows Registry | 读写 | `HKCU\Software\Anchor\device_id` |
| 日志文件 | 本地追加 | `{work_dir}/anchor/anchor.log` |

---

## 3. 模块分层

```mermaid
flowchart TB
    subgraph apiLayer [API Layer]
        anchor_h["include/anchor.h"]
        anchor_cc["src/anchor.cc"]
    end

    subgraph coreLayer [Core Layer]
        anchor_core["Anchor anchor_core"]
    end

    subgraph bizLayer [Business Layer]
        anchor_report["AnchorReport"]
        common_service["CommonService"]
    end

    subgraph infraLayer [Infrastructure Layer]
        context["Context"]
        anchor_db["AnchorDb"]
        http_reporter["HttpReporter"]
        aes_crypt["AESCrypt"]
    end

    subgraph thirdParty [Third Party]
        boost["Boost Asio/Beast"]
        mbedtls["mbedTLS"]
        spdlog["spdlog"]
        sqlite["SQLite3 + sqlite_orm"]
        nlohmann["nlohmann/json"]
    end

    anchor_h --> anchor_cc
    anchor_cc --> anchor_core
    anchor_core --> anchor_report
    anchor_report --> common_service
    anchor_report --> anchor_db
    anchor_report --> http_reporter
    anchor_report --> aes_crypt
    anchor_core --> context
    anchor_report --> context
    http_reporter --> boost
    aes_crypt --> mbedtls
    anchor_core --> spdlog
    anchor_db --> sqlite
    anchor_report --> nlohmann
```

### 3.1 模块职责表

| 层级 | 模块 | 关键文件 | 职责 |
|------|------|----------|------|
| API 层 | C ABI | `include/anchor.h`, `src/anchor.cc` | 对外稳定接口，参数校验，C/C++ 类型转换 |
| 核心层 | `Anchor` | `src/anchor_core.h`, `src/anchor_core.cc` | 生命周期管理、日志初始化、模块编排 |
| 业务层 | `AnchorReport` | `src/report/anchor_report.h`, `src/report/anchor_report.cc` | 事件管道：JSON 组装 → 加密 → 入库 → 定时上报 |
| 业务层 | `CommonService` | `src/common/common_service.h`, `src/common/common_service.cc` | Windows 元数据采集与工具函数 |
| 基础设施 | `Context` | `src/context/context.h`, `src/context/context.cc` | 双 `io_context` 线程运行时 |
| 基础设施 | `AnchorDb` | `src/database/database.h`, `src/database/database.cc` | SQLite ORM 封装（sqlite_orm） |
| 基础设施 | `HttpReporter` | `src/report/http_report.h`, `src/report/http_report.cc` | Boost.Beast 同步 HTTP POST |
| 基础设施 | `AESCrypt` | `src/crypt/crypt.h`, `src/crypt/crypt.cc` | mbedTLS AES-256-CBC 加解密 |

### 3.2 类关系

```mermaid
classDiagram
    class Anchor {
        +Start(Config) AnchorResult
        +Report(title, data, priority) AnchorResult
        -InitWorkPath_(work_dir)
        -InitLogger_()
        -anchor_report_ AnchorReport
        -logger_ spdlog::logger
        -work_path_ string
    }

    class AnchorReport {
        +Start()
        +InsertData(AnchorData)
        -impl_ AnchorReportImpl
    }

    class AnchorReportImpl {
        +Start()
        +InsertData(AnchorData)
        -Init_()
        -ReportCache_()
        -NextCycle_()
        -MakeDbData_(AnchorData) AnchorDb::Data
        -GenReportData_(vector) string
        -ReportData_(string) bool
        -db_ AnchorDb
        -crypt_ AESCrypt
        -timer_ deadline_timer
        -common_service_ CommonService
    }

    class AnchorDb {
        +InsertData(Data)
        +QueryData(limit) vector
        +DeleteDatas(vector)
        -impl_ AnchorDbImpl
    }

    class CommonService {
        +user_id string
        +app_version string
        +custom_data json
        +device_id string
        +lifecycle_id string
        +GetRandomId() string
        +GetProcessTime() string
    }

    class Context {
        +Start()
        +GetMainContext() io_context
        +GetReportContext() io_context
        +GetReportStrand() strand
        -main_thread_ thread
        -report_thread_ thread
    }

    Anchor --> AnchorReport
    AnchorReport --> AnchorReportImpl
    AnchorReportImpl --> AnchorDb
    AnchorReportImpl --> AESCrypt
    AnchorReportImpl --> CommonService
    AnchorReportImpl --> HttpReporter
    Anchor --> Context
    AnchorReportImpl --> Context
```

---

## 4. 核心数据流

### 4.1 事件上报全流程

```mermaid
sequenceDiagram
    participant Caller as Caller Thread
    participant API as anchor.cc
    participant Core as Anchor
    participant Report as AnchorReportImpl
    participant AES as AESCrypt
    participant DB as AnchorDb
    participant HTTP as HttpReporter
    participant Server as Analytics Server

    Caller->>API: Anchor_Report(title, data, priority)
    API->>Core: Report(title, data, priority)
    Core->>Report: InsertData(AnchorData)
    Report->>Report: post to report_strand

    Note over Report: report_strand 串行执行
    Report->>Report: MakeDbData_() 组装 JSON
    Report->>AES: Encrypt(json_string)
    AES-->>Report: ciphertext
    Report->>DB: InsertData(encrypted row)

    Note over Report: 每 5 秒 timer 触发
    Report->>DB: QueryData(10) ORDER BY priority DESC
    DB-->>Report: encrypted rows
    loop 每条记录
        Report->>AES: Decrypt(content)
        AES-->>Report: json_string
    end
    Report->>Report: GenReportData_() JSON array
    Report->>HTTP: POST body
    HTTP->>Server: HTTP/1.1 POST
    Server-->>HTTP: 200 OK
    Report->>DB: DeleteDatas(uploaded rows)
    Report->>Report: NextCycle_() reschedule timer
```

### 4.2 事件入库详细流程

`MakeDbData_()` 组装单条事件的完整 JSON：

```
AnchorData { title, data, priority }
    │
    ├─ 合并 CommonService 元数据
    │   user_id, app_version, app_name, custom_data
    │   system_version, device_name, device_id
    │   anchor_version, lifecycle_id
    │
    ├─ 添加运行时字段
    │   priority, timestamp (ctime), process_time, report_id (random)
    │
    ├─ json_data.dump() → plaintext JSON string
    │
    ├─ AESCrypt::Encrypt(plaintext) → ciphertext
    │
    └─ AnchorDb::Data { id=-1, priority, timestamp(ms), content=ciphertext }
         → SQLite INSERT
```

### 4.3 批量上报详细流程

`ReportCache_()` 每 5 秒执行：

```
1. if data_caches_ empty → data_caches_ = db_->QueryData(10)
2. if data_caches_ not empty:
     a. GenReportData_(data_caches_) → JSON array string
     b. ReportData_(body) → HttpReporter POST
     c. if success → db_->DeleteDatas(data_caches_); clear cache
3. NextCycle_() → timer expires_at += 5s → async_wait → ReportCache_()
```

**失败重试机制：** 若 HTTP 返回非 200 或抛异常，`data_caches_` 不清空，下一周期直接使用缓存重传，不再查询 DB。

---

## 5. 线程模型

### 5.1 线程架构

```mermaid
flowchart TB
    subgraph callerThreads [Caller Threads]
        T1["App Thread 1"]
        T2["App Thread 2"]
        TN["App Thread N"]
    end

    subgraph sdkThreads [SDK Background Threads]
        MainThread["main_thread_"]
        ReportThread["report_thread_"]
    end

    subgraph strands [Strands]
        MainStrand["main_strand_"]
        ReportStrand["report_strand_"]
    end

    T1 & T2 & TN -->|"Anchor_Report post"| ReportStrand
    MainThread --> MainStrand
    ReportThread --> ReportStrand
    ReportStrand -->|"DB ops, timer, HTTP"| ReportThread
```

### 5.2 Context 单例

`Context::GetGlobalContext()` 管理两个独立的 `boost::asio::io_context`：

| 组件 | 线程 | Strand | 用途 |
|------|------|--------|------|
| `main_context_` | `main_thread_` | `main_strand_` | Timer 挂载（`deadline_timer` 绑定 main_context） |
| `report_context_` | `report_thread_` | `report_strand_` | DB 操作、上报逻辑、timer 回调（通过 `wrap` 投递） |

**启动流程（`Context::Start`）：**

1. 检查 `is_start_` 原子标志，防止重复启动
2. 创建 `main_thread_`，循环调用 `main_context_.run()`
3. 创建 `report_thread_`，循环调用 `report_context_.run()`

**销毁流程（`Context::~Context`）：**

1. 设置 `is_stop_ = true`
2. `join()` 两个线程

> **注意：** `Anchor_Destroy` 当前不触发 Context 停止，后台线程在进程退出时由 OS 回收。

### 5.3 线程安全分析

| 操作 | 线程 | 安全机制 |
|------|------|----------|
| `Anchor_Report` | 任意调用线程 | `post` 到 `report_strand`，立即返回 |
| `InsertData` | report_strand | 串行执行 |
| `ReportCache_` | report_strand（timer 回调 wrap） | 串行执行 |
| `AESCrypt` | report_strand only | 标注 **non thread-safe**，仅在 strand 上使用 |
| `HttpReporter::Report` | report_strand | **同步阻塞**，占用 report 线程直至 HTTP 完成 |

### 5.4 阻塞点

`HttpReporter::Report()` 使用静态 `boost::asio::io_context ioc` 进行同步 DNS 解析、TCP 连接、HTTP 读写。在 report 线程上阻塞，期间：
- 新的 `InsertData` 可 post 到 strand 队列（不丢失）
- 但 DB 写入和下一批上报需等待 HTTP 完成

---

## 6. 数据库设计

### 6.1 ER 图

```mermaid
erDiagram
    anchor_data {
        int id PK "AUTOINCREMENT"
        int priority "上报优先级"
        int timestamp "毫秒 epoch"
        blob content "AES 加密 JSON"
    }
```

### 6.2 存储路径

```
{work_dir}/
└── anchor/
    ├── anchor.db      ← SQLite 数据库
    └── anchor.log     ← SDK 日志
```

### 6.3 ORM 映射

使用 **sqlite_orm** 头文件库，表定义于 `database.cc`：

```cpp
make_table("anchor_data",
    make_column("id", &AnchorDb::Data::id, primary_key().autoincrement()),
    make_column("priority", &AnchorDb::Data::priority),
    make_column("timestamp", &AnchorDb::Data::timestamp),
    make_column("content", &AnchorDb::Data::content))
```

### 6.4 查询策略

```cpp
storage_->get_all<AnchorDb::Data>(
    order_by(&AnchorDb::Data::priority).desc(),
    limit(limit_size));
```

- 按 `priority` 降序排列，高优先级事件优先上报
- 每次最多取 10 条（硬编码）
- 所有写操作包裹在 `transaction_guard` 中

---

## 7. 加密方案

### 7.1 密钥派生

```mermaid
flowchart LR
    Salt["anchor_salt"] --> PBKDF2
    Password["anchor_password"] --> PBKDF2
    PBKDF2["PBKDF2-HMAC-SHA256 1000 iter"] --> Key["32-byte AES Key"]
    Key --> AES["AES-256-CBC"]
    ZeroIV["IV = 16 bytes zero"] --> AES
    Plaintext["JSON string"] --> AES
    AES --> Ciphertext["BLOB in SQLite"]
```

| 参数 | 值 |
|------|-----|
| 算法 | AES-256-CBC |
| 密钥派生 | PBKDF2-HMAC-SHA256 |
| 迭代次数 | 1000 |
| 密钥长度 | 32 bytes (256 bits) |
| IV | 16 bytes 全零（固定） |
| 填充 | PKCS7 |
| 库 | mbedTLS |

### 7.2 加解密接口

```cpp
class AESCrypt : public Crypt {
    static std::string GetKey(const std::string& salt, const std::string password);
    std::string Encrypt(const std::string& input);
    std::string Decrypt(const std::string& input);
};
```

- 构造时传入派生密钥，内部持有独立的 encrypt/decrypt `mbedtls_cipher_context_t`
- 失败时返回空字符串，不抛异常
- **Thread-unsafe：** 仅在 `report_strand` 上使用

### 7.3 安全考量

| 方面 | 当前状态 | 风险 |
|------|----------|------|
| 密钥管理 | salt/password 硬编码 | 逆向可提取密钥 |
| IV | 全零固定 | 相同明文产生相同密文 |
| 传输 | 明文 HTTP | 网络窃听 |
| 存储 | AES 加密 | 本地 DB 文件不可直接读取 |

---

## 8. HTTP 上报协议

### 8.1 请求格式

| 属性 | 值 |
|------|-----|
| Method | `POST` |
| URL | `http://{host}:{port}{topic}` |
| HTTP Version | 1.1 |
| Content-Type | `application/json` |
| User-Agent | Boost.Beast 版本字符串 |

### 8.2 请求体

JSON 字符串数组，每个元素为一条事件的完整 JSON（解密后）：

```json
[
  "{\"title\":\"event_1\",\"data\":\"payload_1\",\"report_id\":\"abc...\",...}",
  "{\"title\":\"event_2\",\"data\":\"payload_2\",\"report_id\":\"def...\",...}"
]
```

### 8.3 响应处理

```cpp
auto res_status = res.result();
if (res_status != http::status::ok) {
    return false;  // 保留本地数据，下周期重试
}
return true;  // 删除本批数据
```

- 仅检查 HTTP 状态码是否为 200
- 不解析响应体内容
- 异常（DNS 失败、连接超时等）catch 后返回 false

### 8.4 HttpReporter 构建器模式

```cpp
HttpReporter reporter(logger);
reporter.Host(host)
        .Port(port)
        .Topic(topic)
        .Body(json_array_string)
        .Report();  // 同步执行，返回 bool
```

---

## 9. 元数据采集

`CommonService` 在构造时自动采集以下信息：

| 字段 | 采集方式 | 持久化 |
|------|----------|--------|
| `system_version` | `GetVersionExA` → `"major.minor.build"` | 每次进程启动重新采集 |
| `device_name` | `GetComputerNameA` | 每次进程启动重新采集 |
| `device_id` | 注册表读取，不存在则生成 32 字符随机 ID 并写入 | `HKCU\Software\Anchor\device_id` |
| `lifecycle_id` | 进程启动时生成 32 字符随机 ID | 进程级 static 变量 |
| `anchor_version` | CMake `PROJECT_VER` 宏 | 编译时确定 |
| `process_time` | `GetProcessTimes` → 本地时间格式化 | 每次调用实时获取 |
| `timestamp` | `std::ctime(now)` | 每次事件写入时获取 |

**随机 ID 生成：** 32 字符，字符集 `[0-9A-Za-z]`，使用 `std::mt19937_64`。

---

## 10. 日志系统

### 10.1 初始化

`Anchor::InitLogger_()` 创建双 sink logger：

| Sink | 输出目标 | 级别 |
|------|----------|------|
| `stdout_color_sink_mt` | 控制台（彩色） | trace |
| `basic_file_sink_mt` | `{work_dir}/anchor/anchor.log`（追加模式） | trace |

### 10.2 格式

```
[%c] [%s:%#] [%l] %v
```

- `%c` — 时间戳
- `%s:%#` — 源文件:行号
- `%l` — 日志级别
- `%v` — 消息内容

### 10.3 编译宏

```cmake
add_definitions(-DSPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_TRACE)
```

---

## 11. 构建架构

### 11.1 构建流程

```mermaid
flowchart LR
    CMake["CMakeLists.txt"] --> Config["configure_file anchor_config.h"]
    CMake --> Spdlog["add_subdirectory spdlog"]
    CMake --> Mbedtls["add_subdirectory mbedtls"]
    CMake --> LibStatic["Anchor_static.lib"]
    CMake --> LibShared["Anchor_shared.dll"]
    CMake --> Examples["examples/ optional"]
    CMake --> Tests["tests/ optional"]
```

### 11.2 编译产物

| 产物 | 类型 | 条件 |
|------|------|------|
| `Anchor_static.lib` | 静态库 | `BUILD_ANCHOR_STATIC_LIBS=ON` |
| `Anchor_shared.dll` | 动态库 | `BUILD_ANCHOR_SHARED_LIBS=ON` |
| `anchor_example.exe` | 示例 | `BUILD_ANCHOR_EXAMPLES=ON` |
| `anchor_test.exe` | 单元测试 | `BUILD_ANCHOR_TEST=ON` |

### 11.3 源文件组成

```
ANCHOR_SRCS:
  third_party/sqlite/sqlite3.c
  database/database.cc
  crypt/crypt.cc
  report/anchor_report.cc
  report/http_report.cc
  common/common_service.cc
  context/context.cc
  anchor.cc
  anchor_core.cc
```

### 11.4 链接依赖

```
Anchor_static/shared → spdlog, mbedtls_static, winmm, iphlpapi, ws2_32, dbghelp, Kernel32
```

### 11.5 辅助构建脚本

`scripts/build.py`：
- 清理 `build/` 目录
- CMake 生成 VS2022 工程（x64 Debug）
- 可选 `--test`、`--example` 开关
- 并行编译（`-parallel 8`）

---

## 12. 第三方依赖

所有依赖 vendored 于 `src/third_party/`：

| 库 | 版本/来源 | 用途 | 集成方式 |
|----|-----------|------|----------|
| Boost | Header-only subset | Asio, Beast, JSON | include path |
| mbedTLS | library/ | AES, PBKDF2 | `add_subdirectory` → `mbedtls_static` |
| spdlog | include/ | 日志 | `add_subdirectory` |
| SQLite3 | sqlite3.c | 嵌入式数据库 | 直接编译 |
| sqlite_orm | sqlite_orm.h | C++ ORM | header-only |
| nlohmann/json | json.hpp | JSON 序列化 | header-only |

**测试依赖：**
- GoogleTest — `googletest/`（`BUILD_ANCHOR_TEST=ON`）

**测试服务器依赖（Rust）：**
- `tiny_http` — HTTP 服务器
- `tokio` — 异步运行时
- `serde` / `serde_json` — 序列化

---

## 13. 设计模式

| 模式 | 应用位置 | 说明 |
|------|----------|------|
| **Pimpl** | `AnchorReport`, `AnchorDb`, `AESCrypt` | 隐藏实现，减少编译依赖 |
| **Singleton** | `Context::GetGlobalContext()` | 全局唯一运行时 |
| **Builder** | `HttpReporter` | 链式配置 Host/Port/Topic/Body |
| **Strategy** | `Crypt` 抽象基类 | `AESCrypt` 实现加解密 |
| **C ABI Facade** | `anchor.h` → `Anchor` 类 | C 接口包装 C++ 实现 |

---

## 14. 目录结构

```
AnchorPoint/
├── CMakeLists.txt                 # 根构建配置
├── README.md                      # 项目入口文档
├── include/
│   └── anchor.h                   # 唯一公共头文件
├── src/
│   ├── CMakeLists.txt             # 库构建配置
│   ├── anchor.cc                  # C API 实现
│   ├── anchor_core.h/.cc          # 核心 Anchor 类
│   ├── anchor_common.h            # 返回码枚举
│   ├── anchor_config.h.in         # 版本号模板
│   ├── common/                    # 元数据采集
│   ├── context/                   # 线程运行时
│   ├── crypt/                     # 加密模块
│   ├── database/                  # SQLite 封装
│   ├── report/                    # 上报管道 + HTTP
│   └── third_party/               #  vendored 依赖
├── examples/                      # 集成示例
├── tests/                         # 单元测试
├── scripts/build.py               # Windows 构建脚本
├── server/                        # Rust 测试服务器
└── docs/
    ├── requirements.md            # 需求文档
    └── architecture.md            # 本文档
```

---

## 15. 扩展点与演进方向

基于当前架构，以下方向可独立演进而不破坏 C ABI：

| 方向 | 当前限制 | 建议方案 |
|------|----------|----------|
| HTTPS 支持 | 明文 HTTP | `HttpReporter` 增加 SSL context（Boost.Beast + OpenSSL/mbedTLS） |
| 可配置参数 | 间隔/批量硬编码 | `AnchorConfig` 扩展字段或配置文件 |
| 优雅停机 | Destroy 不 flush | `AnchorReport::Stop()` 停止 timer、flush 队列、join 线程 |
| 事件类型 | 无枚举 | 上层 SDK 封装，或扩展 `AnchorReport` 增加 type 字段 |
| 密钥管理 | 硬编码 | 密钥配置文件或 Windows DPAPI |
| 跨平台 | Windows only | `CommonService` 抽象平台接口，条件编译 |
| 错误回调 | 无通知机制 | C API 增加 callback 函数指针 |
| 队列上限 | 无限制 | DB 层增加容量检查与淘汰策略 |

---

## 16. 参考文档

- [需求文档](requirements.md) — 功能/非功能需求、数据格式、验收标准
- [README](../README.md) — 快速开始与集成指南
