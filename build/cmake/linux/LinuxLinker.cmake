find_package(SDL2 REQUIRED)
target_link_libraries(Spark ${SDL2_LIBRARIES})

find_package(OpenGL REQUIRED)
target_link_libraries(Spark OpenGL::OpenGL glew)

find_package(TBB REQUIRED COMPONENTS tbb)
target_link_libraries(Spark tbb)

find_package(Vulkan REQUIRED)
find_library(SHADERC_LIBRARY NAMES shaderc_shared shaderc REQUIRED)
target_link_libraries(Spark Vulkan::Vulkan ${SHADERC_LIBRARY})
