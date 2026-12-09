cmake_minimum_required(VERSION 3.21)
project(CathPqStatusBadgeMock LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Test)
get_filename_component(wallet "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
# Compile the production controller unchanged; substitute only wallet transport
# and scanner results, whose canonical-chain implementation has separate tests.
configure_file("${wallet}/pqstatusbadge.cpp" "${CMAKE_CURRENT_BINARY_DIR}/pqstatusbadge.cpp" COPYONLY)
configure_file("${wallet}/pqstatusbadge.h" "${CMAKE_CURRENT_BINARY_DIR}/pqstatusbadge.h" COPYONLY)
add_executable(cath_pq_status_badge_mock main.cpp stubs.h
    "${CMAKE_CURRENT_BINARY_DIR}/pqstatusbadge.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/pqstatusbadge.h"
    "${wallet}/cath_pq_release_schedule.cpp")
target_include_directories(cath_pq_status_badge_mock PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_CURRENT_LIST_DIR}" "${wallet}")
target_compile_definitions(cath_pq_status_badge_mock PRIVATE
    CATH_WALLET_PQ_MAINNET_CANDIDATE CATH_PQ_MAINNET_RELEASE=1 CATH_PQ_LINK_HEIGHT=4657ULL)
target_link_libraries(cath_pq_status_badge_mock PRIVATE Qt6::Core Qt6::Test)
enable_testing()
add_test(NAME pq_status_badge_snapshot_qt COMMAND cath_pq_status_badge_mock)
