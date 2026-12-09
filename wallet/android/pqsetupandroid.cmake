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
    if(CATH_WALLET_PQ_MIGRATION_LAB OR CATH_WALLET_PQ_MAINNET_CANDIDATE)
        target_sources(cath_pq_android_crypto PRIVATE pqpaymentv6.cpp pqpaymentv6.h pqenvelope.h)
        target_include_directories(cath_pq_android_crypto PRIVATE "${SODIUM_INCLUDE_DIR}")
        target_link_libraries(cath_pq_android_crypto PRIVATE "${SODIUM_LIBRARY}")
        target_compile_definitions(cath_pq_android_crypto PRIVATE SODIUM_STATIC)
        if(CATH_WALLET_PQ_MIGRATION_LAB)
            target_compile_definitions(cath_pq_android_crypto PRIVATE CATH_WALLET_PQ_MIGRATION_LAB)
        else()
            target_compile_definitions(cath_pq_android_crypto PRIVATE CATH_WALLET_PQ_MAINNET_CANDIDATE)
        endif()
    endif()
    if(CATH_WALLET_PQ_STAKE_SUPPORT)
        target_sources(cath_pq_android_crypto PRIVATE pqstakewire.cpp pqstakewire.h)
        target_compile_definitions(cath_pq_android_crypto PRIVATE CATH_WALLET_PQ_STAKE_SUPPORT)
    endif()
    set(exports "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/pqsetupandroid.exports")
    target_link_options(cath_pq_android_crypto PRIVATE
        "-Wl,--version-script=${exports}" "-Wl,--exclude-libs,ALL" "-Wl,-z,defs")
    set_property(TARGET cath_pq_android_crypto APPEND PROPERTY LINK_DEPENDS "${exports}")

    target_sources(${target} PRIVATE pqbackupandroidio.cpp)
    target_link_libraries(${target} PRIVATE cath_pq_android_crypto)
    # Qt 6.7's Android deployment settings split colon-separated library
    # paths on Unix, corrupting a TARGET_FILE generator expression. Use a
    # deterministic single-config output path for the explicitly built lib.
    set(pq_libdir "${CMAKE_CURRENT_BINARY_DIR}/pq-android-lib")
    set_target_properties(cath_pq_android_crypto PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${pq_libdir}")
    set_property(TARGET ${target} APPEND PROPERTY QT_ANDROID_EXTRA_LIBS
        "${pq_libdir}/libcathpqsetup_${ANDROID_ABI}.so")
endfunction()
