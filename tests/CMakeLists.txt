find_package(Qt6 6.5 REQUIRED COMPONENTS Test)

add_executable(demo_rules_test unit/rules_test.cpp)
target_link_libraries(demo_rules_test PRIVATE monitoring)
set_target_properties(demo_rules_test PROPERTIES AUTOMOC OFF AUTOUIC OFF)
add_test(NAME demo_rules COMMAND demo_rules_test)

# 集成测试在本机启动窗口，通信相关用例使用回环地址和临时端口。
foreach(name IN ITEMS ui read storage flow)
    set(target demo_${name}_test)
    qt_add_executable(${target} integration/${name}_test.cpp)
    target_link_libraries(${target} PRIVATE thermopress_ui Qt6::Test Qt6::Network)
    if(NOT name STREQUAL "ui")
        target_sources(${target} PRIVATE support/device.h)
        target_include_directories(${target} PRIVATE support)
    endif()
    if(NOT name STREQUAL "flow")
        add_test(NAME demo_${name} COMMAND ${target} -platform offscreen)
    endif()
endforeach()
set_tests_properties(demo_ui demo_read demo_storage PROPERTIES TIMEOUT 65)

add_test(NAME demo_cycles COMMAND demo_flow_test -platform offscreen cycles)
set_tests_properties(demo_cycles PROPERTIES TIMEOUT 50)
if(DEMO_SOAK_TEST)
    add_test(NAME demo_soak COMMAND demo_flow_test -platform offscreen stability)
    set_tests_properties(demo_soak PROPERTIES TIMEOUT 2100
        ENVIRONMENT "DEMO_SOAK_SECONDS=1800;QTEST_FUNCTION_TIMEOUT=2050000")
endif()
