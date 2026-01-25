# Hiding Game example CMake
cmake_minimum_required(VERSION 3.16)

project(hiding-game LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# Find OpenGL
find_package(OpenGL REQUIRED)

# Fetch GLFW (windowing)
FetchContent_Declare(
	glfw
	GIT_REPOSITORY https://github.com/glfw/glfw.git
	GIT_TAG        3.3.8
)
set(GLFW_BUILD_EXAMPLES OFF CACHE INTERNAL "")
set(GLFW_BUILD_TESTS OFF CACHE INTERNAL "")
set(GLFW_BUILD_DOCS OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(glfw)

# Fetch GLAD (OpenGL loader)
FetchContent_Declare(
	glad
	GIT_REPOSITORY https://github.com/Dav1dde/glad.git
	GIT_TAG        v0.1.36
)
FetchContent_MakeAvailable(glad)

# Fetch ImGui
FetchContent_Declare(
	imgui
	GIT_REPOSITORY https://github.com/ocornut/imgui.git
	GIT_TAG        v1.89.8
)
FetchContent_MakeAvailable(imgui)

# Create an ImGui static library (include renderer/backends for GLFW+OpenGL3)
add_library(imgui STATIC
	${imgui_SOURCE_DIR}/imgui.cpp
	${imgui_SOURCE_DIR}/imgui_demo.cpp
	${imgui_SOURCE_DIR}/imgui_draw.cpp
	${imgui_SOURCE_DIR}/imgui_tables.cpp
	${imgui_SOURCE_DIR}/imgui_widgets.cpp
	${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
	${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)

target_include_directories(imgui PUBLIC
	${imgui_SOURCE_DIR}
	${imgui_SOURCE_DIR}/backends
)

# Tell ImGui backend to use GLAD as loader
target_compile_definitions(imgui PUBLIC IMGUI_IMPL_OPENGL_LOADER_GLAD)

target_link_libraries(imgui PUBLIC glfw glad OpenGL::GL)

# Collect sources for the example executable (drop your .cpp files here)
file(GLOB_RECURSE HIDING_GAME_SOURCES CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/*.c"
)

if(NOT HIDING_GAME_SOURCES)
	message(WARNING "No source files found in ${CMAKE_CURRENT_SOURCE_DIR}. Add a main.cpp to build the example.")
else()
	add_executable(hiding-game ${HIDING_GAME_SOURCES})

	target_link_libraries(hiding-game PRIVATE
		libdop::libdop
		imgui
	)

	target_include_directories(hiding-game PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
	target_compile_features(hiding-game PRIVATE cxx_std_20)
endif()

# Helpful notes:
# - Place your example source (e.g. `main.cpp`) in this folder.
# - The executable will link `libdop::libdop`, `imgui`, and OpenGL.
# - Build example from the repo root or add this tests dir via `add_subdirectory(Tests/hiding-game)`.


