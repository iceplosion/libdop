# FetchContent is used to fetch the TaskFlow repository
include(FetchContent)

# Define and fetch the TaskFlow repository
FetchContent_Declare(
    Taskflow
    GIT_REPOSITORY https://github.com/taskflow/taskflow.git
    GIT_TAG master # You can specify a specific tag or branch here
)

FetchContent_MakeAvailable(Taskflow)

# The Taskflow library is header-only and provides the target "Taskflow"
# We create an alias for consistency with our naming convention (TaskFlow)
if(TARGET Taskflow AND NOT TARGET TaskFlow)
    add_library(TaskFlow ALIAS Taskflow)
endif()
