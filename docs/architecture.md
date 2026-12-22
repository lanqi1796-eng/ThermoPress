# 架构与源码导读

[返回首页](../README.md) · [构建说明](build.md) · [测试与复现](verification.md)

## 一条采样怎样到达界面

```mermaid
flowchart TD
    U["主窗口 · 连接与手动读取"] -->|跨线程信号| C["ModbusClient · 工作线程"]
    T["采集定时器"] --> C
    C -->|FC03| D["模拟器或设备"]
    D --> R{"返回有效的 10 个寄存器？"}
    R -->|是| S["带会话号与时间的 Sample"]
    R -->|否| F["读数失效，按错误类型决定重连"]
    S -->|registersReady| V["主线程核对会话号"]
    V --> A["更新表格与告警等级"]
    V --> B["更新温压曲线"]
    A -->|等级变化| L["界面日志与本地文件"]
    F --> L
```

1. [main.cpp](../src/main.cpp) 创建应用和主窗口。[MainWindow::bindClient](../src/ui/mainwindow.cpp) 把通信对象移入工作线程，在该线程启动后初始化定时器。
2. 点击“读取数据”和自动轮询都进入 [ModbusClient::request](../src/communication/modbusclient.cpp)。上次读取仍在进行时，定时触发只累计一次“跳过”。这个限制防止慢设备造成请求积压。
3. `finishRead` 检查错误码、功能码、寄存器类型、起始偏移和数量。通过校验后发出 `registersReady`。断开时主窗口递增会话号，排队中的旧结果不会刷新下一次连接。
4. `MainWindow::showRegisters` 用同一个 [Sample](../src/core/monitoring.h) 更新表格、曲线和告警。只有等级变化才追加相应的事件日志。

## 寄存器表

站号固定为 1。功能码 03 从协议偏移 0 开始一次读取 10 个无符号 16 位整数。使用 Modbus Slave 时设置起始地址 0、数量 10，设备端口与客户端保持一致。

| 编号 | 偏移 | 测量项 | 正常 | 预警 | 高告警 |
| --- | ---: | --- | --- | --- | --- |
| 40001 | 0 | 温度 °C | < 50 | 50 至 69 | ≥ 70 |
| 40002 | 1 | 压力 kPa | < 500 | 500 至 699 | ≥ 700 |
| 40003 至 40010 | 2 至 9 | 预留 | 展示原值 | — | — |

需要修改阈值时，调整 [monitoring.h](../src/core/monitoring.h) 的 `channels`，同时更新[边界测试](../tests/unit/rules_test.cpp)。更换设备映射时还应核对模拟器和测试报文。

## 故障和恢复

| 触发条件 | 程序处理 |
| --- | --- |
| 自动轮询时上一条请求未完成 | 跳过本轮。周期可设 100 至 10000 ms |
| 异常码或返回数量不符 | 清空失效读数并记录错误。下一次有效读数恢复显示 |
| 读取超时 | 单次超时 1 秒，连续 3 次后重连。若残缺响应在 2 秒内仍未结束，重建连接 |
| 网络断开或连接等待超过 5 秒 | 间隔 3 秒重连，最多 3 次。收到有效采样后重置重试次数 |
| 主动断开 | 取消轮询和重连，丢弃旧会话消息。被取消的在途请求可能使发送数比成功与失败之和多 1 |

手动重新连接会清空旧曲线。自动恢复会保留窗口内旧点，并在恢复处另起一段。[TrendWidget](../src/ui/trendwidget.cpp) 使用单调时钟裁剪最近 60 秒的采样，另设 4096 点上限。日志和读数时间使用本地时钟。

## 如何修改界面与保存逻辑

- [mainwindow.ui](../src/ui/mainwindow.ui) 保存静态布局、表头、清空日志、退出和周期框联动。曲线区域已提升为 `TrendWidget`。用 Designer 修改布局，构建时由 AUTOUIC 生成 `ui_mainwindow.h`。
- [mainwindow.cpp](../src/ui/mainwindow.cpp) 处理按钮操作、线程间信号和运行状态。新增交互时，先检查 Designer 中是否已经连接相同信号。
- [localstore.cpp](../src/storage/localstore.cpp) 使用 `QSettings` 管理 `settings.ini`。应用参数或连接时保存有效配置，重新启动后保持离线。损坏的配置会回退到界面默认值。
- 在“菜单 → 打开配置和日志目录”中可找到 `logs/YYYY-MM-DD.log`。日志使用 UTF-8，分为 INFO、WARNING、ERROR。清空界面仅移除屏幕记录，界面最多保留 500 行。磁盘保存事件，不逐条保存历史采样。

## 构建目标

[根 CMakeLists.txt](../CMakeLists.txt) 负责入口、选项和安装。[src/CMakeLists.txt](../src/CMakeLists.txt) 声明各模块需要的头文件路径和链接依赖。[tests/CMakeLists.txt](../tests/CMakeLists.txt) 注册测试。

| 目标 | 直接使用的项目模块 | 主要依赖 |
| --- | --- | --- |
| `monitoring` | 无 | 仅 C++17 标准库 |
| `modbus_client` | `monitoring` | Qt Core、Network、SerialBus |
| `local_store` | 无 | Qt Core、Network |
| `thermopress_ui` | `monitoring`、`modbus_client`、`local_store` | Qt Widgets |
| `demo` | `thermopress_ui` | 应用入口 |

界面测试和主程序链接同一个界面库。规则测试只链接 `monitoring`，可以在不启动图形界面的情况下验证阈值、时间窗口和重试次数。
