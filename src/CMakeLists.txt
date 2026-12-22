# 纯 C++ 规则层可单独用于测试，无需链接 Qt。
add_library(monitoring INTERFACE core/monitoring.h)
target_include_directories(monitoring INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/core)

add_library(modbus_client STATIC
    communication/modbusclient.cpp
    communication/modbusclient.h
)
target_include_directories(modbus_client PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/communication)
target_link_libraries(modbus_client
    PUBLIC monitoring Qt6::Core
    PRIVATE Qt6::Network Qt6::SerialBus
)

add_library(local_store STATIC storage/localstore.cpp storage/localstore.h)
target_include_directories(local_store PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/storage)
target_link_libraries(local_store PUBLIC Qt6::Core PRIVATE Qt6::Network)

# 主程序和界面测试共用同一份 AUTOUIC 生成的窗口。
add_library(thermopress_ui STATIC
    ui/mainwindow.cpp ui/mainwindow.h ui/mainwindow.ui
    ui/trendwidget.cpp ui/trendwidget.h
)
target_include_directories(thermopress_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/ui)
target_link_libraries(thermopress_ui PUBLIC Qt6::Widgets monitoring modbus_client local_store)
