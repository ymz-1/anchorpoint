# AnchorPoint SDK 需求文档

**版本：** 1.1.1.1  
**平台：** Windows（C++20 / MSVC）  
**文档语言：** 中文为主，API 与字段保留英文

---

## 1. 项目概述

### 1.1 产品定位

AnchorPoint 是一款面向 **Windows 桌面应用** 的客户端埋点（Analytics / Event Tracking）SDK。集成方通过 C ABI 接口上报自定义事件，SDK 负责本地持久化、加密存储与定时批量 HTTP 上报，保证弱网或离线场景下数据不丢失。

### 1.2 目标用户

- 使用 C/C++ 开发 Windows 桌面应用的团队
- 需要在客户端采集用户行为、业务事件并上报至自建分析服务的场景

### 1.3 核心价值

| 价值点 | 说明 |
|--------|------|
| 离线优先 | 事件先写入 SQLite，网络恢复后自动重传 |
| 低侵入集成 | 4 个 C API 函数即可完成集成 |
| 自动元数据 | 自动采集设备、系统、进程等上下文信息 |
| 多线程安全 | `Anchor_Report` 支持从任意线程并发调用 |

---

## 2. 功能需求

### 2.1 功能需求列表

| 编号 | 需求描述 | 优先级 | 实现位置 |
|------|----------|--------|----------|
| FR-01 | SDK 两阶段生命周期：`Anchor_Create` 初始化工作目录与日志；`Anchor_Start` 启动上报服务；`Anchor_Destroy` 释放资源 | P0 | `src/anchor_core.cc`, `src/anchor.cc` |
| FR-02 | 通用事件上报：调用方传入 `title`（事件名）、`data`（载荷字符串）、`priority`（优先级），无内置 click/pageview 等枚举 | P0 | `include/anchor.h` |
| FR-03 | 自动采集设备与环境元数据：`system_version`、`device_name`、`device_id`、`lifecycle_id`、`anchor_version`、`process_time` 等 | P0 | `src/common/common_service.cc` |
| FR-04 | 本地 SQLite 持久化，进程崩溃或断网期间数据保留在 `{work_dir}/anchor/anchor.db` | P0 | `src/database/database.cc` |
| FR-05 | 本地存储 AES-256-CBC 加密（PBKDF2 密钥派生） | P1 | `src/crypt/crypt.cc` |
| FR-06 | 定时批量 HTTP 上报：每 **5 秒** 触发一次，每批最多 **10 条**，按 `priority DESC` 优先上传 | P0 | `src/report/anchor_report.cc` |
| FR-07 | 上报失败自动重试：HTTP 非 200 时不删除本地记录，下一周期重传 | P0 | `ReportCache_()` |
| FR-08 | 多线程安全：`Anchor_Report` 通过 `report_strand` 异步投递，调用线程立即返回 | P0 | `src/context/context.cc` |
| FR-09 | 日志输出至控制台及 `{work_dir}/anchor/anchor.log`，级别 `SPDLOG_LEVEL_TRACE` | P1 | `src/anchor_core.cc` |
| FR-10 | 提供静态库 `Anchor_static` 与动态库 `Anchor_shared` 两种编译产物 | P1 | `src/CMakeLists.txt` |
| FR-11 | `device_id` 持久化至 Windows 注册表 `HKCU\Software\Anchor\device_id`，保证跨进程设备标识一致 | P1 | `src/common/common_service.cc` |
| FR-12 | 每条事件生成唯一 `report_id`（32 字符随机字符串） | P2 | `MakeDbData_()` |

### 2.2 SDK 生命周期

```
Anchor_Create(work_dir)
    │
    ├─ 启动全局 Context（2 个后台 io_context 线程）
    ├─ 创建 {work_dir}/anchor/ 目录
    └─ 初始化 spdlog（控制台 + anchor.log）
    │
Anchor_Start(anchor, &config)
    │
    ├─ 解析 custom_data 为 JSON
    ├─ 初始化 CommonService（采集设备元数据）
    ├─ 打开 SQLite 数据库
    └─ 启动 5 秒定时上报 timer
    │
Anchor_Report(anchor, title, data, priority)  ← 可并发调用
    │
Anchor_Destroy(anchor)
    └─ 释放 Anchor 实例（当前无优雅停机）
```

### 2.3 事件模型

SDK **不预定义事件类型**。集成方自行约定语义：

| 字段 | 类型 | 说明 | 示例 |
|------|------|------|------|
| `title` | `const char*` | 事件名称/类别 | `"button_click"`, `"page_view"` |
| `data` | `const char*` | 事件载荷（建议 JSON 字符串） | `"{\"page\":\"home\"}"` |
| `priority` | `uint32_t` | 上报优先级，数值越大越优先 | `0`（普通）, `10`（高优） |

---

## 3. 非功能需求

### 3.1 平台与运行环境

| 编号 | 需求 | 说明 |
|------|------|------|
| NFR-01 | 操作系统 | Windows 7 及以上（`_WIN32_WINNT=0x0601`） |
| NFR-02 | 编译器 | MSVC，C++20（`/std:c++20`） |
| NFR-03 | 构建工具 | CMake 3.20+，推荐 Visual Studio 2022 |
| NFR-04 | 架构 | x64（`scripts/build.py` 默认） |

### 3.2 性能

| 编号 | 需求 | 说明 |
|------|------|------|
| NFR-05 | 非阻塞上报 | `Anchor_Report` 投递至 `report_strand` 后立即返回，不阻塞调用线程 |
| NFR-06 | 批量上传 | 每 5 秒最多上传 10 条，减少 HTTP 请求频率 |

### 3.3 可靠性

| 编号 | 需求 | 说明 |
|------|------|------|
| NFR-07 | 离线优先（Persist-first） | 每条事件先加密写入 SQLite，再异步上报 |
| NFR-08 | 上报确认删除 | 仅 HTTP 200 响应时删除本地记录 |
| NFR-09 | 失败重试 | 上报失败保留数据，下一周期（5 秒后）自动重传 |

### 3.4 可维护性

| 编号 | 需求 | 说明 |
|------|------|------|
| NFR-10 | 稳定 C ABI | 对外仅暴露 `include/anchor.h`，内部 C++ 实现可独立演进 |
| NFR-11 | Pimpl 模式 | `AnchorReport` / `AnchorDb` 等核心类使用 pimpl 隔离实现 |

---

## 4. 配置需求

### 4.1 运行时配置（`AnchorConfig`）

在 `Anchor_Start` 时传入，定义于 `include/anchor.h`：

| 字段 | 类型 | 必填 | 说明 |
|------|------|------|------|
| `host` | `const char*` | 是 | HTTP 上报服务器主机名，如 `"localhost"` |
| `port` | `const char*` | 是 | HTTP 端口，字符串形式，如 `"5678"` |
| `topic` | `const char*` | 是 | HTTP POST 路径，如 `"test_topic"` |
| `user_id` | `const char*` | 否 | 用户标识，写入每条事件 |
| `app_version` | `const char*` | 否 | 应用版本号 |
| `app_name` | `const char*` | 否 | 应用名称 |
| `custom_data` | `const char*` | 否 | 自定义 JSON 字符串，合并至每条事件的 `custom_data` 字段；**必须为合法 JSON** |

### 4.2 编译时配置（CMake Options）

| 选项 | 默认值 | 说明 |
|------|--------|------|
| `BUILD_ANCHOR_SHARED_LIBS` | ON | 构建动态库 `Anchor_shared` |
| `BUILD_ANCHOR_STATIC_LIBS` | ON | 构建静态库 `Anchor_static` |
| `BUILD_ANCHOR_EXAMPLES` | OFF | 构建示例程序 |
| `BUILD_ANCHOR_TEST` | OFF | 构建 GoogleTest 单元测试 |
| `BUILD_ANCHOR_FOR_MT` | OFF | 使用 `/MT`/`/MTd` 运行时（默认 `/MD`/`/MDd`） |

### 4.3 硬编码参数（当前不可配置）

| 参数 | 值 | 说明 |
|------|-----|------|
| 上报间隔 | 5 秒 | `anchor_report.cc` 中 timer 周期 |
| 批量大小 | 10 条 | `QueryData(10)` |
| AES salt | `"anchor_salt"` | 密钥派生盐值 |
| AES password | `"anchor_password"` | 密钥派生密码 |
| 工作目录 | `{work_dir}/anchor/` | 数据库与日志存放路径 |
| 数据库文件名 | `anchor.db` | SQLite 文件 |

---

## 5. 数据格式需求

### 5.1 单条事件 JSON Schema

SDK 在 `MakeDbData_()` 中组装以下 JSON，加密后存入 SQLite `content` 字段：

```json
{
  "title": "<调用方 title>",
  "data": "<调用方 data>",
  "user_id": "<AnchorConfig.user_id>",
  "app_version": "<AnchorConfig.app_version>",
  "app_name": "<AnchorConfig.app_name>",
  "custom_data": { },
  "system_version": "10.0.19045",
  "device_name": "MY-PC",
  "device_id": "<32字符，注册表持久化>",
  "anchor_version": "1.1.1.1",
  "lifecycle_id": "<32字符，进程级随机>",
  "priority": 0,
  "timestamp": "Mon Jun 29 12:00:00 2026\n",
  "process_time": "2026-06-29 10:00:00.123",
  "report_id": "<32字符随机 ID>"
}
```

**字段说明：**

| 字段 | 来源 | 说明 |
|------|------|------|
| `title`, `data`, `priority` | 调用方 `Anchor_Report` | 业务事件内容 |
| `user_id`, `app_version`, `app_name` | `AnchorConfig` | 应用级配置 |
| `custom_data` | `AnchorConfig.custom_data` 解析后的 JSON 对象 | 全局自定义字段 |
| `system_version` | Windows `GetVersionExA` | 如 `"10.0.19045"` |
| `device_name` | Windows `GetComputerNameA` | 计算机名 |
| `device_id` | 注册表 `HKCU\Software\Anchor\device_id` | 设备唯一标识，首次生成后持久化 |
| `anchor_version` | CMake `PROJECT_VER` | SDK 版本 |
| `lifecycle_id` | 进程启动时随机生成 | 单次进程生命周期标识 |
| `timestamp` | `std::ctime` 格式字符串 | 事件写入时间 |
| `process_time` | `GetProcessTimes` | 进程启动时间 |
| `report_id` | 随机 32 字符 | 单条事件唯一 ID |

### 5.2 HTTP 上报体格式

- **Method：** `POST`
- **URL：** `http://{host}:{port}{topic}`
- **Header：** `Content-Type: application/json`
- **Body：** JSON **字符串数组**，每个元素为解密后的单条事件 JSON 字符串

示例：

```json
[
  "{\"title\":\"button_click\",\"data\":\"{\\\"page\\\":\\\"home\\\"}\",\"user_id\":\"user_001\",...}",
  "{\"title\":\"page_view\",\"data\":\"{\\\"page\\\":\\\"settings\\\"}\",...}"
]
```

> **注意：** 由于使用 `nlohmann::json::push_back(std::string)`，每条事件在数组中是 **JSON 字符串**（二次转义），服务端需对每个元素再做 JSON 解析。

### 5.3 服务端响应

| 条件 | SDK 行为 |
|------|----------|
| HTTP 200 | 删除本批已上传的本地记录 |
| 非 200 或网络异常 | 保留本地记录，5 秒后重试 |

参考测试服务器（`server/src/main.rs`）返回 `{"code": 0}`，SDK 仅校验 HTTP 状态码，不解析响应体。

### 5.4 SQLite 表结构

**表名：** `anchor_data`

| 列名 | 类型 | 说明 |
|------|------|------|
| `id` | INTEGER PK AUTOINCREMENT | 自增主键 |
| `priority` | INTEGER | 上报优先级 |
| `timestamp` | INTEGER | 写入时间（毫秒 epoch） |
| `content` | BLOB | AES 加密后的 JSON 字符串 |

查询规则：`ORDER BY priority DESC LIMIT 10`

---

## 6. API 需求

### 6.1 公共 C API

```c
// 创建 SDK 实例，work_dir 为工作根目录
Anchor* Anchor_Create(const char* work_dir);

// 启动上报服务，传入网络与应用配置
int32_t Anchor_Start(Anchor* anchor, AnchorConfig* config);

// 上报一条事件（线程安全）
int32_t Anchor_Report(Anchor* anchor, const char* title,
                      const char* data, uint32_t priority);

// 销毁 SDK 实例
void Anchor_Destroy(Anchor* anchor);
```

### 6.2 返回值

| 常量 | 值 | 说明 |
|------|-----|------|
| `kAnchorOk` | 0 | 成功 |
| `kAnchorInvalidParam` | 1 | 参数为空（`anchor`、`title`、`data` 等） |
| `kAnchorUnknown` | -1 | 未知错误 |

### 6.3 参数校验规则

| API | 校验 | 失败返回 |
|-----|------|----------|
| `Anchor_Create` | `work_dir != nullptr` | 返回 `nullptr` |
| `Anchor_Start` | `anchor != nullptr && config != nullptr` | `kAnchorInvalidParam` |
| `Anchor_Report` | `anchor != nullptr && title != nullptr && data != nullptr` | `kAnchorInvalidParam` |
| `Anchor_Destroy` | 无（`nullptr` 安全忽略） | — |

---

## 7. 已知限制与约束

以下限制基于当前实现如实记录，集成方需知悉：

### 7.1 平台限制

- **仅支持 Windows**，源码大量使用 Windows API（注册表、进程信息、计算机名等），无 Linux/macOS 移植。

### 7.2 安全限制

- 传输层为 **明文 HTTP**，不支持 HTTPS/TLS。
- AES 密钥 salt/password **硬编码**于二进制（`anchor_salt` / `anchor_password`）。
- AES IV 为 **全零**，CBC 模式下安全性较弱。
- 无请求签名、无 Token 鉴权机制。
- `device_id` 以明文存储于用户注册表。

### 7.3 功能限制

- 无内置事件类型枚举或 Schema 校验。
- 无本地队列容量上限，极端情况下 SQLite 可能无限增长。
- 无用户侧错误回调或上报状态通知。
- `Anchor_Destroy` **无优雅停机**：不 flush 待上报队列、不停止 timer、不 join 后台线程。
- 未校验 `Anchor_Start` 是否在 `Anchor_Report` 之前调用；若未 Start 则 `anchor_report_` 为空，可能崩溃。
- `custom_data` 非法 JSON 会导致 `Anchor_Start` 内 `nlohmann::json::parse` **抛出未捕获异常**。

### 7.4 上报格式限制

- HTTP Body 为 JSON 字符串数组而非 JSON 对象数组，服务端需二次解析。
- 上报间隔（5 秒）与批量大小（10 条）不可运行时配置。

---

## 8. 验收标准

### 8.1 基本功能验收

| 编号 | 验收项 | 验证方式 |
|------|--------|----------|
| AC-01 | SDK 正常创建与启动 | 调用 `Anchor_Create` + `Anchor_Start`，日志输出 init success |
| AC-02 | 单条事件上报 | 调用 `Anchor_Report`，SQLite 中出现加密记录 |
| AC-03 | 定时批量上报 | 启动测试服务器，5 秒内收到 POST 请求 |
| AC-04 | 上报成功后本地删除 | HTTP 200 后对应记录从 `anchor.db` 移除 |
| AC-05 | 上报失败重试 | 关闭服务器，记录保留；重启服务器后自动重传 |
| AC-06 | 优先级排序 | 高 `priority` 事件优先出现在上报批次中 |

### 8.2 并发验收

参考 `examples/anchor_example.cc`：

- 两个线程各循环 100 次调用 `Anchor_Report`，间隔 500ms。
- 验收：无崩溃、无数据丢失、SQLite 记录数与上报数一致。

### 8.3 单元测试验收

开启 `BUILD_ANCHOR_TEST=ON` 后运行 `anchor_test`：

| 测试文件 | 覆盖模块 |
|----------|----------|
| `tests/test.cc` | `Anchor_Create` 基本流程 |
| `tests/test_crypt.cc` | AES 加解密 roundtrip |
| `tests/test_common_service.cc` | 设备元数据、随机 ID 生成 |
| `tests/test_db.cc` | SQLite CRUD（部分 DISABLED） |
| `tests/test_http.cc` | HTTP POST（DISABLED） |

### 8.4 集成验收

1. 启动 Rust 测试服务器（`server/` 或 `bin/server.exe`），监听 `0.0.0.0:5678`。
2. 运行 `anchor_example`，配置 `host=localhost`, `port=5678`, `topic=test_topic`。
3. 服务器控制台打印收到的 POST body，格式为 JSON 字符串数组。
4. 服务器返回 HTTP 200，SDK 日志无 error。

---

## 9. 术语表

| 术语 | 说明 |
|------|------|
| 埋点 | 在应用中预设采集点，记录用户行为或业务事件 |
| Persist-first | 先持久化再上报的策略，保证离线数据不丢失 |
| Strand | Boost.Asio 串行执行器，保证回调在同一线程顺序执行 |
| Pimpl | Pointer to Implementation，编译防火墙设计模式 |
| C ABI | C 语言应用二进制接口，保证跨编译器调用兼容 |

---

## 10. 参考文档

- [架构文档](architecture.md) — 模块设计、数据流、线程模型
- [README](../README.md) — 快速开始与集成指南
