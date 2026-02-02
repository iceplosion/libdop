# RadixSortTest CMake
# This is a test executable for the libdop project

# Create executable
add_executable(RadixSortTest
    RadixSortTest.cpp
)

# Link against the header-only libdop library
target_link_libraries(RadixSortTest PRIVATE libdop::libdop)

# Explicitly add the Source directory to include path
target_include_directories(RadixSortTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../Source)

# Set C++20 standard
target_compile_features(RadixSortTest PRIVATE cxx_std_20)

# Add as a test
add_test(NAME RadixSortTest COMMAND RadixSortTest)

