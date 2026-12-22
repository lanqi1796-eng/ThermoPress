# 构建、运行与打包

[返回首页](../README.md) · [源码导读](architecture.md) · [测试与复现](verification.md)

## Windows 与 Qt Creator

1. 将仓库放到可以正常写入的位置。打开最外层的 [CMakeLists.txt](../CMakeLists.txt)，它与 `README.md` 同级。`src` 和 `tests` 里的 CMake 文件由根工程自动载入。
2. 选择 **Desktop Qt 6.8.3 MinGW 64-bit** 或其他兼容的桌面 Kit。确认这一套 Qt 安装了 Qt Serial Bus 和 Qt Serial Port。程序使用 Widgets 和 QPainter 绘图。
3. 在“项目 → 构建设置”中选择 Debug，设置新的构建目录。可以放在仓库的 `build/qt-debug` 下，也可以放在仓库以外。每个 Kit 和构建类型分别使用自己的目录。
4. 选择“构建 → 运行 CMake”。看到 `Configuring done` 和 `Generating done` 后，按 `Ctrl+B` 构建，再选目标 `demo`，按 `Ctrl+R` 运行。
5. 从[首页的快速体验](../README.md)启动 Python 模拟器，或让 Modbus Slave 在相同的 IP、端口和站号上监听。

## 命令行

要求 CMake 3.19+、支持 C++17 的编译器和 Qt 6.5+。下列命令使用 Ninja。先打开已配置 Qt 和编译器的终端，切换到仓库根目录。

```shell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

如果使用 MinGW Makefiles，把第一条命令的 `-G Ninja` 换为 `-G "MinGW Makefiles"`，并为新生成器换一个空构建目录。若 CMake 找不到 Qt，可以使用 Qt Creator 提供的 Kit，或通过 `CMAKE_PREFIX_PATH` 指定自己的 Qt 安装前缀。

| 选项 | 默认值 | 效果 |
| --- | --- | --- |
| `BUILD_TESTING` | OFF | 编译并注册 5 组常规测试，需要 Qt Test |
| `DEMO_SOAK_TEST` | OFF | 额外注册 30 分钟测试，自动开启测试构建 |

旧的 `-DDEMO_BUILD_TESTS=ON` 也会启动测试构建。关闭测试时，应同时关闭缓存中已有的旧开关和长测开关。

## Windows 运行包

在 Windows 上用 64 位 Kit 完成 Release 构建后执行以下命令。

```powershell
cmake --build build --target package --config Release
```

[打包脚本](../cmake/Packaging.cmake) 通过 Qt 部署脚本收集运行依赖，使用 CPack 生成 `build/ThermoPress-Windows-x64.zip`。完整解压，双击 `bin/demo.exe`，模拟器和[快速说明](quick-start.txt)也随包提供。Python 仅在使用模拟脚本时需要。

## 遇到 CMake 配置错误时

| 提示 | 先检查什么 |
| --- | --- |
| `source does not match` | `-S` 应指向含 README 的仓库根目录，`-B` 应指向此项目独立的构建目录。移动源码后重新配置到新目录 |
| `Unable to (re)create ... pkgRedirects` | 检查当前 `-B` 下 `CMakeFiles/pkgRedirects` 是否有同名文件，以及目录能否由 CMake 创建、删除。可切换到已知可写的全新构建目录 |
| `No CMake configuration for build type "Debug"` | 在 Qt Creator 的“概要信息”中查看最早的 CMake 错误。核对当前 Kit 与构建类型 |
| 找不到 `Qt6SerialBus` 或 `QModbusTcpClient` | 核对模块的 Qt 版本、平台和编译器是否与当前 Kit 一致 |
| 连接成功但没有读数 | 确认是否使用手动模式。自动模式下核对端口、站号 1、功能码 03 和偏移 0 至 9 |
