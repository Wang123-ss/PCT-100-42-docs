# WiFi 联网及断网重连功能设计

## 概述

为 PCT-100 (ESP32-C3) 新增 WiFi 联网功能，支持：Flash 凭据存储、自动连接、串口配网、断网重连、OLED 显示 IP。

## 架构

新增 `wifi_manager.h/cpp` 模块，遵循项目现有的一对 `.h/.cpp` 模式。修改 `display.h/cpp` 和 `PCT-100.ino`。

### 模块职责

| 模块 | 变更 | 职责 |
|------|------|------|
| `wifi_manager.h/cpp` | 新增 | WiFi STA 模式管理、AP 扫描、串口交互配网、NVS 凭据存取、断网检测与重连 |
| `display.h/cpp` | 修改 | `display_update()` 增加 WiFi 状态参数，OLED 扩展为 5 行布局 |
| `PCT-100.ino` | 修改 | setup() 调用 `wifi_manager_init()`，loop() 调用 `wifi_manager_task()` |

## 启动流程

```
setup()
  ├─ wifi_manager_init()
  │    ├─ 读 NVS("wifi") → ssid / password
  │    ├─ 有凭据 → WiFi.begin(ssid, password)，超时 15s
  │    │    ├─ 成功 → 打印 IP，进入主循环
  │    │    └─ 失败 → 降级到扫描选网
  │    └─ 无凭据 → 扫描选网（串口阻塞交互）
  │         ├─ WiFi.scanNetworks() → 打印编号列表
  │         ├─ Serial.readStringUntil('\n') 选 SSID
  │         ├─ Serial.readStringUntil('\n') 输入密码
  │         ├─ WiFi.begin() → 成功
  │         │    ├─ 保存 ssid/password 到 NVS
  │         │    └─ 打印 IP
  │         └─ 失败 → 打印错误，进入主循环（后续靠重连）
  └─ loop() → wifi_manager_task() 每 10s 检测重连
```

## 重连机制

- `wifi_manager_task()` 在 loop() 中每轮调用
- 检测 `WiFi.status() != WL_CONNECTED` 且距上次重试 > 10s
- 有 NVS 凭据 → 用凭据重连
- 无凭据 → 串口提示用户配网
- 连接成功后自动清除重连计数

## OLED 显示

布局从 4 行压缩为 5 行（行间距 12px，12px 文泉驿字体）：

| 行 | Y | 内容 |
|----|---|------|
| 1 | 12 | 模式:自动/手动 + 总闸:ON/OFF |
| 2 | 24 | 光照:xxx/xxx lx |
| 3 | 36 | 温度:xx.x/30.0°C |
| 4 | 48 | 灯光:ON/OFF + 风扇:ON/OFF |
| 5 | 60 | WiFi:已连接(IP) 或 "未连接" |

`display_update()` 签名变更：
```cpp
void display_update(float temperature_c, uint8_t temp_valid,
                    float light_lux, float light_threshold_lx,
                    uint8_t main_on, uint8_t lamp_on,
                    uint8_t fan_on, uint8_t auto_mode,
                    uint8_t wifi_connected, const char *wifi_ip);
```

调用处（PCT-100.ino）从 `wifi_manager` 获取连接状态和 IP 字符串。

## wifi_manager 接口

```cpp
void wifi_manager_init(void);       // setup() 中调用
void wifi_manager_task(void);       // loop() 中调用
uint8_t wifi_is_connected(void);    // 供 display 调用
const char* wifi_get_ip_str(void);  // 供 display 调用
```

## NVS 存储

- 使用 ESP32 `Preferences` 库
- 命名空间: `"wifi"`
- Key: `ssid` (String), `pass` (String)
- 只在连接成功后写入，失败不覆盖原有凭据

## 依赖

- `<WiFi.h>` — ESP32 Arduino core 内置
- `<Preferences.h>` — ESP32 Arduino core 内置
- 无需额外安装库

## 文件变更清单

| 文件 | 操作 |
|------|------|
| `wifi_manager.h` | 新建 |
| `wifi_manager.cpp` | 新建 |
| `display.h` | 修改 - 函数签名增加 wifi 参数 |
| `display.cpp` | 修改 - 5 行布局，显示 WiFi 行 |
| `PCT-100.ino` | 修改 - 引入 wifi_manager，setup/loop 调用，display_update 传参 |
| `version.h` | 修改 - 版本号升为 V1.3 |
