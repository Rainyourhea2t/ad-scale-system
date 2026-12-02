cmake_minimum_required(VERSION 3.21)
project(AdScaleSystem VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Sql)

add_executable(ad-scale-system WIN32
    src/main.cpp
    src/mainwindow.cpp
    src/mainwindow.h
    src/pages/patientpage.cpp
    src/pages/patientpage.h
    src/pages/assessmentpage.cpp
    src/pages/assessmentpage.h
    src/pages/searchpage.cpp
    src/pages/searchpage.h
    src/storage/database.cpp
    src/storage/database.h
    src/storage/recordservice.cpp
    src/storage/recordservice.h
    src/reports/reportservice.cpp
    src/reports/reportservice.h
    src/demo/demorecordservice.cpp
    src/demo/demorecordservice.h
    src/shared/service_contract.h
)
target_include_directories(ad-scale-system PRIVATE src)
target_link_libraries(ad-scale-system PRIVATE Qt6::Widgets Qt6::Sql)

#将建表语句编入程序，运行时无需依赖工作目录。
qt_add_resources(ad-scale-system "storage_schema"
    PREFIX "/storage"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/storage"
    FILES src/storage/schema.sql
)

if(MSVC)
    target_compile_options(ad-scale-system PRIVATE /utf-8 /W4)
else()
    target_compile_options(ad-scale-system PRIVATE -Wall -Wextra -Wpedantic)
endif()

# 按需编译本地数据库测试，普通构建默认关闭。
option(AD_SCALE_BUILD_TESTS "Build storage tests" OFF)
if(AD_SCALE_BUILD_TESTS)
    enable_testing()
    add_executable(patient-storage-test
        tests/patient_storage_test.cpp
        src/storage/database.cpp
        src/storage/recordservice.cpp
    )
    target_include_directories(patient-storage-test PRIVATE src)
    target_link_libraries(patient-storage-test PRIVATE Qt6::Core Qt6::Sql)
    qt_add_resources(patient-storage-test "test_storage_schema"
        PREFIX "/storage"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/storage"
        FILES src/storage/schema.sql
    )
    if(MSVC)
        target_compile_options(patient-storage-test PRIVATE /utf-8 /W4)
    else()
        target_compile_options(patient-storage-test PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME patient-storage COMMAND patient-storage-test)
endif()
