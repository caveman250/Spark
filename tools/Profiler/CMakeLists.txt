cmake_minimum_required(VERSION 3.28)
set(CMAKE_CXX_STANDARD 23)

set(ROOT_DIR ../..)
include(include/Spark)

setup_spark_target(SparkProfiler false "")

get_filename_component(APP_DIR_PATH ${APP_ABSOLUTE_PATH}/.. ABSOLUTE)
get_filename_component(BUILD_SCRIPTS_PATH ${ROOT_DIR}/build/ ABSOLUTE)
execute_process(COMMAND ${PYTHON_EXE} UnityBatcher.py ${APP_DIR_PATH}/unity.conf ${PLATFORM}
        WORKING_DIRECTORY ${BUILD_SCRIPTS_PATH})

file(GLOB GAME_SOURCES ${APP_DIR_PATH}/unity/src_*.unity.cpp)
target_sources(SparkProfiler PRIVATE ${GAME_SOURCES})
target_include_directories(SparkProfiler PRIVATE ${APP_ABSOLUTE_PATH})
