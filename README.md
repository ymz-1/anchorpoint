<p align="center">
  <img src="docs/anchor_logo.png" alt="AnchorPoint SDK" width="64"/>
</p>

# AnchorPoint SDK

Windows 平台 C++ 客户端埋点 SDK，提供离线优先的事件采集、AES 加密本地存储与定时 HTTP 批量上报能力。

**版本：** 1.1.1.1

## 功能特性

- **离线优先（Persist-first）** — 事件先加密写入 SQLite，网络恢复后自动重传
- **AES-256 加密存储** — 本地数据库内容 AES-256-CBC 加密
- **定时批量上报** — 每 5 秒批量上传最多 10 条，按优先级排序
- **多线程安全** — `Anchor_Report` 支持从任意线程并发调用
- **自动元数据** — 自动采集设备名、系统版本、device_id 等上下文
- **简洁 C API** — 4 个函数完成集成，支持静态库与动态库

## 环境要求

| 项目 | 要求 |
|------|------|
| 操作系统 | Windows 7+ |
| 编译器 | MSVC（Visual Studio 2022 推荐） |
| C++ 标准 | C++20 |
| 构建工具 | CMake 3.20+ |
| 架构 | x64 |

## 快速开始

### 1. 编译 SDK

**方式一：CMake 手动构建**

```bash
mkdir build && cd build
cmake .. -G "Visual Studio 17 2022" -DCMAKE_BUILD_TYPE=Debug
cmake --build . --config Debug
```

**方式二：构建脚本**

```bash
# 仅编译 SDK
python scripts/build.py

# 编译 SDK + 示例
python scripts/build.py --example

# 编译 SDK + 单元测试
python scripts/build.py --test
```

编译产物位于 `build/x64-Debug/src/`：
- `Anchor_static.lib` — 静态库
- `Anchor_shared.dll` — 动态库

### 2. 启动测试服务器

项目内置 Rust 测试服务器，用于本地验证上报：

```bash
# 方式一：使用预编译二进制
bin/server.exe

# 方式二：从源码编译
cd server && cargo run
```

服务器监听 `0.0.0.0:5678`，收到 POST 请求后打印 body 并返回 `{"code": 0}`。

### 3. 运行示例

```bash
# 编译示例（若未编译）
python scripts/build.py --example

# 运行
build/x64-Debug/examples/anchor_example.exe
```

示例会从两个线程并发上报 200 条事件到 `localhost:5678`。

## 集成指南

### 链接 SDK

在 CMake 项目中：

```cmake
# 静态库
target_link_libraries(your_app PRIVATE Anchor_static)

# 或动态库
target_link_libraries(your_app PRIVATE Anchor_shared)
target_include_directories(your_app PRIVATE path/to/AnchorPoint/include)
```

### C API 使用

```cpp
#include "include/anchor.h"

int main() {
    // 1. 创建实例，指定工作目录
    Anchor* anchor = Anchor_Create("D:/anchor");
    if (!anchor) return -1;

    // 2. 配置并启动
    AnchorConfig config;
    config.host = "localhost";
    config.port = "5678";
    config.topic = "test_topic";
    config.user_id = "user_001";
    config.app_version = "1.0.0";
    config.app_name = "my_app";
    config.custom_data = "{\"channel\":\"official\"}";

    Anchor_Start(anchor, &config);

    // 3. 上报事件（线程安全，可并发调用）
    Anchor_Report(anchor, "button_click", "{\"button\":\"submit\"}", 0);
    Anchor_Report(anchor, "page_view", "{\"page\":\"home\"}", 5);

    // 4. 销毁
    Anchor_Destroy(anchor);
    return 0;
}
```

### AnchorConfig 字段

| 字段 | 类型 | 必填 | 说明 |
|------|------|------|------|
| `host` | `const char*` | 是 | 上报服务器主机名 |
| `port` | `const char*` | 是 | 上报服务器端口 |
| `topic` | `const char*` | 是 | HTTP POST 路径 |
| `user_id` | `const char*` | 否 | 用户标识 |
| `app_version` | `const char*` | 否 | 应用版本号 |
| `app_name` | `const char*` | 否 | 应用名称 |
| `custom_data` | `const char*` | 否 | 自定义 JSON 字符串（必须为合法 JSON） |

### 返回值

| 常量 | 值 | 说明 |
|------|-----|------|
| `kAnchorOk` | 0 | 成功 |
| `kAnchorInvalidParam` | 1 | 参数无效 |
| `kAnchorUnknown` | -1 | 未知错误 |

### 事件约定

SDK 不预定义事件类型，由集成方自行约定 `title` 语义：

```cpp
// 点击事件
Anchor_Report(anchor, "button_click", "{\"button\":\"login\"}", 0);

// 页面浏览
Anchor_Report(anchor, "page_view", "{\"page\":\"settings\"}", 0);

// 高优先级事件
Anchor_Report(anchor, "crash_report", "{\"stack\":\"...\"}", 100);
```

`data` 建议使用 JSON 字符串，`priority` 越大越优先上报。

## 事件数据格式

### 单条事件（SDK 自动组装）

每条 `Anchor_Report` 调用会被扩展为完整 JSON：

```json
{
  "title": "button_click",
  "data": "{\"button\":\"login\"}",
  "user_id": "user_001",
  "app_version": "1.0.0",
  "app_name": "my_app",
  "custom_data": {"channel": "official"},
  "system_version": "10.0.19045",
  "device_name": "MY-PC",
  "device_id": "a1b2c3d4...",
  "anchor_version": "1.1.1.1",
  "lifecycle_id": "x9y8z7w6...",
  "priority": 0,
  "timestamp": "Mon Jun 29 12:00:00 2026\n",
  "process_time": "2026-06-29 10:00:00.123",
  "report_id": "random32chars..."
}
```

### HTTP 上报体

SDK 将多条事件打包为 JSON 字符串数组 POST 到服务器：

```
POST http://localhost:5678/test_topic
Content-Type: application/json

["{\"title\":\"button_click\",...}", "{\"title\":\"page_view\",...}"]
```

服务端需对每个数组元素再做 JSON 解析。

## 目录结构

```
AnchorPoint/
├── include/anchor.h          # 公共 C API 头文件
├── src/                      # SDK 源码
│   ├── anchor_core.cc        # 核心逻辑
│   ├── common/               # 元数据采集
│   ├── context/              # 线程运行时
│   ├── crypt/                # AES 加密
│   ├── database/             # SQLite 持久化
│   ├── report/               # 上报管道 + HTTP
│   └── third_party/          # 第三方依赖
├── examples/                 # 集成示例
├── tests/                    # 单元测试
├── server/                   # Rust 测试服务器
├── scripts/build.py          # 构建脚本
├── bin/                      # 预编译二进制
└── docs/                     # 文档
    ├── requirements.md       # 需求文档
    └── architecture.md       # 架构文档
```

## CMake 编译选项

| 选项 | 默认值 | 说明 |
|------|--------|------|
| `BUILD_ANCHOR_SHARED_LIBS` | ON | 构建动态库 |
| `BUILD_ANCHOR_STATIC_LIBS` | ON | 构建静态库 |
| `BUILD_ANCHOR_EXAMPLES` | OFF | 构建示例程序 |
| `BUILD_ANCHOR_TEST` | OFF | 构建单元测试 |
| `BUILD_ANCHOR_FOR_MT` | OFF | 使用 /MT 运行时 |

## 已知限制

- **仅支持 Windows** — 使用 Windows API 采集元数据，无 Linux/macOS 版本
- **明文 HTTP** — 不支持 HTTPS/TLS 传输
- **硬编码密钥** — AES salt/password 编译进二进制
- **无优雅停机** — `Anchor_Destroy` 不 flush 待上报队列
- **custom_data 须为合法 JSON** — 否则 `Anchor_Start` 可能崩溃

完整限制说明见 [需求文档](docs/requirements.md#7-已知限制与约束)。

## 文档

| 文档 | 说明 |
|------|------|
| [需求文档](docs/requirements.md) | 功能/非功能需求、数据格式、验收标准 |
| [架构文档](docs/architecture.md) | 模块设计、数据流、线程模型、协议 |

## License

待补充
