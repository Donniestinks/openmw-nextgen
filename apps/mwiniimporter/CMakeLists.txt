# The importer apart from its `main`, which the tool and `components-tests` (Modern Morrow's importer tests) both
# link.
add_library(openmw-iniimporter-lib OBJECT)
target_sources(
    openmw-iniimporter-lib
    PRIVATE
        importer.cpp
    PUBLIC
        FILE_SET HEADERS
            BASE_DIRS
                "${PROJECT_SOURCE_DIR}"
            FILES
                importer.hpp
)
target_link_libraries(openmw-iniimporter-lib PUBLIC openmw-components)

add_executable(openmw-iniimporter)
target_sources(openmw-iniimporter PRIVATE main.cpp)
target_link_libraries(
    openmw-iniimporter
    PRIVATE
        Boost::program_options
        openmw-iniimporter-lib
)
