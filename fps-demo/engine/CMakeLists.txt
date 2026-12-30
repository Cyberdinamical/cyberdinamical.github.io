cmake_minimum_required(VERSION 3.24)
project(FpsMovementSim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release)
endif()

# ---- Jolt Physics, pinned --------------------------------------------------
# Same settings for every platform so the browser and native builds behave alike.
set(CROSS_PLATFORM_DETERMINISTIC ON CACHE BOOL "" FORCE)
set(CPP_RTTI_ENABLED ON CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(ENABLE_OBJECT_STREAM OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)

include(FetchContent)
FetchContent_Declare(
	JoltPhysics
	GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
	GIT_TAG v5.7.0
	GIT_SHALLOW TRUE
	SOURCE_SUBDIR Build)
FetchContent_MakeAvailable(JoltPhysics)

# ---- Simulation library: world, level and player movement ------------------
add_library(fps_sim STATIC
	sim/Config.h
	sim/Level.h
	sim/Level.cpp
	sim/Player.h
	sim/Player.cpp
	sim/Sim.h
	sim/Sim.cpp)
target_link_libraries(fps_sim PUBLIC Jolt)

if (EMSCRIPTEN)
	# Browser build: sim.js + sim.wasm, loaded by ../web/main.js
	add_executable(sim api/sim_api.cpp)
	target_link_libraries(sim PRIVATE fps_sim)
	target_link_options(sim PRIVATE
		--no-entry
		-sMODULARIZE=1
		-sEXPORT_ES6=1
		-sENVIRONMENT=web,node
		-sALLOW_MEMORY_GROWTH=1
		-sINITIAL_MEMORY=67108864
		-sSTACK_SIZE=2097152
		-sEXPORTED_RUNTIME_METHODS=UTF8ToString,HEAPF32
		-sEXPORTED_FUNCTIONS=_malloc,_free)
else()
	# Headless movement checks
	add_executable(movement_tests tests/movement_tests.cpp)
	target_link_libraries(movement_tests PRIVATE fps_sim)
	enable_testing()
	add_test(NAME movement_tests COMMAND movement_tests)
endif()
