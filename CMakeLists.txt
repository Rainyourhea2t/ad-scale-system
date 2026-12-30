cmake_minimum_required(VERSION 3.21)
project(AdScaleSystem VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Sql PrintSupport Network)

include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(QXlsx
    URL https://codeload.github.com/QtExcel/QXlsx/tar.gz/refs/tags/v1.5.1.1
    URL_HASH SHA256=70e424ad47529e16cd8ad1bad2ccc561af1eb50ef8ee45f1b50cb277f9a12730
    SOURCE_SUBDIR QXlsx
)
FetchContent_MakeAvailable(QXlsx)

add_library(ad-scale-reports STATIC
    src/reports/reportservice.cpp
    src/reports/reportservice.h
    src/reports/excelreport.cpp
    src/reports/excelreport.h
)
target_include_directories(ad-scale-reports PUBLIC src)
target_link_libraries(ad-scale-reports PUBLIC Qt6::Core Qt6::Sql PRIVATE QXlsx::QXlsx)

set(AD_SCALE_RULES
    src/storage/scales/mocab-1.0.json
    src/storage/scales/adascog-1.0.json
    src/storage/scales/avlth-1.0.json
    src/storage/scales/bnt-1.0.json
    src/storage/scales/cdr-1.0.json
    src/storage/scales/ecog-1.0.json
    src/storage/scales/ehi-1.0.json
    src/storage/scales/ess-1.0.json
    src/storage/scales/faq-1.0.json
    src/storage/scales/gds-1.0.json
    src/storage/scales/hama-1.0.json
    src/storage/scales/hamd17-1.0.json
    src/storage/scales/mes-1.0.json
    src/storage/scales/mmse-1.0.json
    src/storage/scales/npi-1.0.json
    src/storage/scales/psqi-1.0.json
    src/storage/scales/rbdsq-1.0.json
    src/storage/scales/scd-1.0.json
    src/storage/scales/scdq9-1.0.json
    src/storage/scales/stt-1.0.json
    src/storage/scales/vft-1.0.json
)

add_executable(ad-scale-system WIN32
    src/main.cpp
    src/mainwindow.cpp
    src/pages/research.cpp
    src/storage/clinical.cpp
    src/reports/clinicalreport.cpp
    src/pages/entry.cpp
    src/mainwindow.h
    src/pages/patientpage.cpp
    src/pages/patientpage.h
    src/pages/searchpage.cpp
    src/pages/searchpage.h
    src/storage/database.cpp
    src/storage/unified/writer.cpp
    src/storage/database.h
    src/storage/recordservice.cpp
    src/storage/recordservice.h
    src/storage/assessmentvalidation.cpp
    src/storage/dataimport.cpp
    src/storage/assessmentvalidation.h
    src/demo/demorecordservice.cpp
    src/demo/demorecordservice.h
    src/shared/service_contract.h
)
qt_add_resources(ad-scale-system "clinic_fixture" PREFIX "/fixtures"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/sample-data/mocab-v1"
    FILES sample-data/mocab-v1/mocab-demo-v1.json)
qt_add_resources(ad-scale-system "workspace_icons" PREFIX "/" BASE src/pages FILES src/pages/chevron.xpm)
qt_add_resources(ad-scale-system "manual" PREFIX "/" BASE docs FILES docs/manual.md)
target_include_directories(ad-scale-system PRIVATE src)
target_link_libraries(ad-scale-system PRIVATE Qt6::Widgets Qt6::Network Qt6::PrintSupport Qt6::Sql ad-scale-reports)

#将建表语句编入程序，运行时无需依赖工作目录。
qt_add_resources(ad-scale-system "storage_schema"
    PREFIX "/storage"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/storage"
    FILES src/storage/unified/spec/verify-sqlite.sql src/storage/unified/spec/sqlite.sql src/storage/unified/rules.json src/storage/schema.sql ${AD_SCALE_RULES}
)

foreach(target IN ITEMS ad-scale-system ad-scale-reports)
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8 /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()

# 按需编译项目测试，普通构建默认关闭。
option(AD_SCALE_BUILD_TESTS "Build project tests" OFF)
if(AD_SCALE_BUILD_TESTS)
    enable_testing()
    target_compile_definitions(ad-scale-system PRIVATE AD_WORKSTATION_TESTS)
    function(add_storage_test test_name test_source)
        set(test_target "${test_name}-test")
        add_executable(${test_target}
            ${test_source}
            src/storage/database.cpp
    src/storage/unified/writer.cpp
            src/storage/recordservice.cpp
            src/storage/assessmentvalidation.cpp
            src/storage/dataimport.cpp
        )
        target_include_directories(${test_target} PRIVATE src)
        target_link_libraries(${test_target} PRIVATE Qt6::Core Qt6::Sql)
        string(REPLACE "-" "_" resource_name "${test_name}_schema")
        qt_add_resources(${test_target} "${resource_name}"
            PREFIX "/storage"
            BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/storage"
            FILES src/storage/unified/spec/verify-sqlite.sql src/storage/unified/spec/sqlite.sql src/storage/unified/rules.json src/storage/schema.sql ${AD_SCALE_RULES}
        )
        if(MSVC)
            target_compile_options(${test_target} PRIVATE /utf-8 /W4)
        else()
            target_compile_options(${test_target} PRIVATE -Wall -Wextra -Wpedantic)
        endif()
        add_test(NAME ${test_name} COMMAND ${test_target})
    endfunction()
    add_storage_test(patient-storage tests/patient_storage_test.cpp)
    add_storage_test(assessment-query tests/assessment_query_test.cpp)
    add_storage_test(assessment-storage tests/assessment_storage_test.cpp)
    add_storage_test(multi-scale tests/multi_scale_test.cpp)
    target_link_libraries(multi-scale-test PRIVATE ad-scale-reports)
    add_storage_test(data-import tests/data_import_test.cpp)
    target_link_libraries(data-import-test PRIVATE ad-scale-reports)
    add_test(NAME p1-recovery COMMAND data-import-test --p1 "${CMAKE_CURRENT_SOURCE_DIR}/sample-data/p1")
    add_test(NAME simulation-data COMMAND data-import-test --simulation-data
        "${CMAKE_CURRENT_SOURCE_DIR}/sample-data/mocab-v1")

    add_storage_test(record-report-integration tests/record_report_integration_test.cpp)
    qt_add_resources(record-report-integration-test "test_workspace_icons" PREFIX "/" BASE src/pages FILES src/pages/chevron.xpm)
    qt_add_resources(record-report-integration-test "test_manual" PREFIX "/" BASE docs FILES docs/manual.md)
    target_sources(record-report-integration-test PRIVATE
        src/mainwindow.cpp
    src/pages/research.cpp
    src/storage/clinical.cpp
    src/reports/clinicalreport.cpp
    src/pages/entry.cpp
        src/pages/patientpage.cpp
        src/pages/searchpage.cpp
    )
    target_link_libraries(record-report-integration-test PRIVATE
        Qt6::Widgets Qt6::Network Qt6::PrintSupport ad-scale-reports QXlsx::QXlsx)
    target_compile_definitions(record-report-integration-test PRIVATE AD_ACCESS_TEST)
    add_test(NAME access COMMAND record-report-integration-test --access)
    set_tests_properties(access PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 240)
    add_test(NAME clinical-cycle COMMAND record-report-integration-test --clinical)
    set_tests_properties(clinical-cycle PROPERTIES TIMEOUT 90 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME migration COMMAND record-report-integration-test --migration)
    set_tests_properties(migration PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME workflow COMMAND record-report-integration-test --workflow)
    set_tests_properties(workflow PROPERTIES TIMEOUT 80 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME entry-flow COMMAND record-report-integration-test --entry)
    add_test(NAME trial-isolation COMMAND record-report-integration-test --trial-isolation)
    # This test opens every scale twice and walks the guided forms, including both SCD modes.
    set_tests_properties(entry-flow PROPERTIES TIMEOUT 90 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    set_tests_properties(record-report-integration PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)

    add_executable(excel-export-test
        tests/excel_export_test.cpp
        src/demo/demorecordservice.cpp
    )
    target_link_libraries(excel-export-test PRIVATE ad-scale-reports QXlsx::QXlsx)
    if(MSVC)
        target_compile_options(excel-export-test PRIVATE /utf-8 /W4)
    else()
        target_compile_options(excel-export-test PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME excel-export COMMAND excel-export-test)
endif()
