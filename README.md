# ThermoPress

**基于 Qt 6 和 Modbus TCP 的温度与压力监控系统**

通过一条 Modbus 请求读取 10 个保持寄存器，在同一个窗口中查看设备状态、分级告警和最近 60 秒的趋势。项目附带本机模拟器，可以直接演示设备掉线、超时和恢复。


## 项目运行截图

![项目运行截图](docs/images/monitor.png)
![项目运行截图](docs/images/trends.png)

## 快速体验

1. 用 Qt Creator 打开仓库根目录的 [CMakeLists.txt](CMakeLists.txt)。选择安装了 Serial Bus 和 Serial Port 的 Qt 6.5 或更新版本，指定新的构建目录。运行目标是 `demo`。
2. 在仓库根目录打开终端，启动模拟器。只需 Python 3 标准库，保持这个窗口打开。

```shell
python tools/demo_device.py 1502
```

3. 在“参数配置”中输入 `127.0.0.1`，**把默认端口 502 改为 1502**。勾选自动采集，周期设为 1000 ms。应用参数后，回到“设备监控”点击“连接设备”。
4. 检查初始读数 **36 °C、420 kPa**。切到“数据曲线”，在模拟器终端逐条输入下列命令，每条命令后等待读数变化。

| 输入 | 观察结果 |
| --- | --- |
| `51 720` | 温度预警，压力高告警。相同等级持续期间只记一次告警 |
| `36 420` | 两项恢复正常，日志分别记录变化 |
| `drop` | 设备断开后表格显示 `--`，自动重连成功后曲线从新的一段开始 |
| `q` | 退出模拟器。演示结束时可以先在界面上断开连接 |

![温压曲线中保留了掉线期间的空白](docs/images/trends.png)

## 源码导航

| 入口 | 职责 |
| --- | --- |
| [src/main.cpp](src/main.cpp) | 创建应用和主窗口 |
| [src/core/](src/core/) | 纯 C++ 采样结构、报警阈值、时间窗口和重试规则 |
| [src/communication/](src/communication/) | Modbus TCP 连接、异步读取、超时与重连 |
| [src/storage/](src/storage/) | 校验设备配置，读写 INI，按日追加事件日志 |
| [src/ui/](src/ui/) | Qt Designer 窗口、信号与槽、表格和趋势图 |
| [tests/](tests/) | 单元测试、集成测试和本机测试设备 |
| [tools/](tools/) | Python 设备模拟器与独立读数校验脚本 |
| [cmake/](cmake/) | 安装、Qt 依赖部署和 Windows ZIP 打包 |
| [docs/](docs/) | 使用说明、架构图、界面截图和测试记录 |

想跟踪一次采样，可以从 [ModbusClient::request](src/communication/modbusclient.cpp) 看到 `finishRead`，再跟随 `registersReady` 信号进入 [MainWindow::showRegisters](src/ui/mainwindow.cpp)。表格和曲线共享同一条采样记录。

## 构建与测试

需要 C++17、CMake 3.19+ 和 Qt 6.5+。在已配置 Qt、编译器和 Ninja 的终端中运行以下命令。测试会在本机创建临时设备，无需另开模拟器。

```shell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

[GitHub Actions 工作流](.github/workflows/ci.yml) 会在推送和拉取请求时构建并执行 5 组测试。30 分钟连续采集测试可按需启用。原版在 Linux、Qt 6.8.3 和本机模拟设备上以 1 秒周期完成 1,801 次成功读取，含连接后的首次立即读取。[查看逐分钟记录](docs/results/soak.txt)

## 使用范围

当前版本只读单台设备，使用功能码 03、站号 1、偏移 0 至 9。温度和压力的单位、映射与阈值为演示约定，详见[寄存器表](docs/architecture.md)。验证使用本机模拟设备，尚未进行真实 PLC 联调。

选题参考 [Qt6_IndustrialMonitorDemo](https://github.com/xqj6666/Qt6_IndustrialMonitorDemo)。
