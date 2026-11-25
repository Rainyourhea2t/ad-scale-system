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
