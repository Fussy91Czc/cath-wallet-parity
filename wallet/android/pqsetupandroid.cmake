function(cath_add_android_pq_setup target)
    set(archive "${CATH_ANDROID_PQ_OPENSSL_ROOT}/lib/libcrypto.a")
    set(headers "${CATH_ANDROID_PQ_OPENSSL_ROOT}/include")
    if(NOT EXISTS "${archive}" OR NOT EXISTS "${headers}/openssl/opensslv.h")
        message(FATAL_ERROR "Set CATH_ANDROID_PQ_OPENSSL_ROOT to the Android OpenSSL 3.5+ static installation")
    endif()

    add_library(cath_pq_android_crypto SHARED pqbackup.cpp pqsetupcrypto.cpp)
    set_target_properties(cath_pq_android_crypto PROPERTIES
        OUTPUT_NAME "cathpqsetup_${ANDROID_ABI}" AUTOMOC OFF)
    target_include_directories(cath_pq_android_crypto PRIVATE "${headers}")
    target_link_libraries(cath_pq_android_crypto PRIVATE Qt6::Core "${archive}" dl)
    set(exports "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/pqsetupandroid.exports")
    target_link_options(cath_pq_android_crypto PRIVATE
        "-Wl,--version-script=${exports}" "-Wl,--exclude-libs,ALL" "-Wl,-z,defs")
    set_property(TARGET cath_pq_android_crypto APPEND PROPERTY LINK_DEPENDS "${exports}")

    target_sources(${target} PRIVATE pqbackupandroidio.cpp)
    target_link_libraries(${target} PRIVATE cath_pq_android_crypto)
    set_property(TARGET ${target} APPEND PROPERTY QT_ANDROID_EXTRA_LIBS "$<TARGET_FILE:cath_pq_android_crypto>")
endfunction()
