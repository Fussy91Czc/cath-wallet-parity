cmake_minimum_required(VERSION 3.21)
project(CathWallet VERSION 1.0.7 LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.5 REQUIRED COMPONENTS Quick QuickControls2 Multimedia Network)
qt_standard_project_setup(REQUIRES 6.5)

find_path(SODIUM_INCLUDE_DIR sodium.h REQUIRED)
find_library(SODIUM_LIBRARY NAMES sodium libsodium REQUIRED)

qt_add_executable(cath-wallet main.cpp wallet.cpp wallet.h devwallet.cpp devwallet.h nativewallet.cpp nativewallet.h altarcatalog.h nodebridge.cpp nodebridge.h preferences.cpp preferences.h mining.cpp mining.h desktopstartup.cpp desktopstartup.h confessional.cpp confessional.h embedded_miner.cpp embedded_miner.h biblereader.cpp biblereader.h walletbooks.cpp walletbooks.h walletupdates.cpp walletupdates.h)
add_subdirectory(vendor/randomx EXCLUDE_FROM_ALL)
target_include_directories(cath-wallet PRIVATE vendor/randomx/src)
target_link_libraries(cath-wallet PRIVATE randomx)
qt_add_resources(cath-wallet cath_languages PREFIX "/i18n" BASE translations FILES translations/cath_en.qm translations/cath_de.qm)
target_include_directories(cath-wallet PRIVATE "${SODIUM_INCLUDE_DIR}")
target_compile_definitions(cath-wallet PRIVATE SODIUM_STATIC)
target_link_libraries(cath-wallet PRIVATE Qt6::Network "${SODIUM_LIBRARY}")
set_target_properties(cath-wallet PROPERTIES WIN32_EXECUTABLE TRUE MACOSX_BUNDLE TRUE)
target_compile_definitions(cath-wallet PRIVATE CATH_WALLET_VERSION="${PROJECT_VERSION}")
if(WIN32)
    enable_language(RC)
    target_sources(cath-wallet PRIVATE assets/cath-wallet.rc)
    target_include_directories(cath-wallet PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/assets")
    qt_add_resources(cath-wallet cath_brand PREFIX "/cath-brand" BASE assets FILES assets/cath-coin-logo.png)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    option(CATH_LINUX_LEGACY "Check the Debian 11 wallet release channel" OFF)
    if(CATH_LINUX_LEGACY)
        target_compile_definitions(cath-wallet PRIVATE CATH_LINUX_LEGACY)
    endif()
endif()
target_link_libraries(cath-wallet PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia)
qt_add_qml_module(cath-wallet
    URI CathWallet
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    QML_FILES Main.qml BookButton.qml BookField.qml NativePage.qml MiningPage.qml SettingsPage.qml BiblePage.qml LanguageSwitch.qml BooksPage.qml StakingPage.qml ConfessionalPage.qml AltarPage.qml AltarSymbol.qml
    RESOURCES assets/bible-cover.jpg assets/devnet-summary.json assets/payment-demo.json
)
if(NOT ANDROID)
    set(bible_dir android/assets/biblia)
    qt_add_resources(cath-wallet cath_bible PREFIX "/biblia" BASE ${bible_dir} FILES
        ${bible_dir}/cs.json ${bible_dir}/en.json ${bible_dir}/de.json
        ${bible_dir}/obalka-cs.jpg ${bible_dir}/obalka-en.jpg ${bible_dir}/obalka-de.jpg
        ${bible_dir}/file0.jpg ${bible_dir}/file1.jpg ${bible_dir}/druhy-breh.jpg)
endif()
if(ANDROID)
    set(CATH_ANDROID_OPENSSL_DIR "" CACHE PATH "Directory with Android ARM64 OpenSSL 3 shared libraries")
    if(NOT EXISTS "${CATH_ANDROID_OPENSSL_DIR}/libcrypto_3.so" OR
       NOT EXISTS "${CATH_ANDROID_OPENSSL_DIR}/libssl_3.so")
        message(FATAL_ERROR "Set CATH_ANDROID_OPENSSL_DIR to the matching Android OpenSSL libraries")
    endif()
    set(CATH_ANDROID_WALLET_ENGINE "" CACHE FILEPATH "Android arm64 CATH wallet RPC executable named libcathwallet_rpc.so")
    if(NOT EXISTS "${CATH_ANDROID_WALLET_ENGINE}")
        message(FATAL_ERROR "Set CATH_ANDROID_WALLET_ENGINE to the CATH ARM64 wallet engine")
    endif()
    set_target_properties(cath-wallet PROPERTIES
        QT_ANDROID_EXTRA_LIBS "${CATH_ANDROID_OPENSSL_DIR}/libcrypto_3.so;${CATH_ANDROID_OPENSSL_DIR}/libssl_3.so;${CATH_ANDROID_WALLET_ENGINE}"
        QT_ANDROID_PACKAGE_NAME "eu.lajkto.cathwallet"
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
        QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
        QT_ANDROID_VERSION_CODE 107
        QT_ANDROID_MIN_SDK_VERSION 26
        QT_ANDROID_TARGET_SDK_VERSION 34
    )
endif()

include(CTest)
if(BUILD_TESTING AND NOT ANDROID)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        qt_add_executable(test-startup tests/test_desktopstartup.cpp desktopstartup.cpp desktopstartup.h)
        target_link_libraries(test-startup PRIVATE Qt6::Test)
        add_test(NAME desktop-startup COMMAND test-startup)
    endif()
    qt_add_executable(test-miner tests/test_miner.cpp embedded_miner.cpp embedded_miner.h)
    target_include_directories(test-miner PRIVATE vendor/randomx/src)
    target_compile_definitions(test-miner PRIVATE CATH_WALLET_VERSION="${PROJECT_VERSION}")
    target_link_libraries(test-miner PRIVATE Qt6::Network Qt6::Test randomx)
    add_test(NAME miner-shared-and-solo COMMAND test-miner)
    set_tests_properties(miner-shared-and-solo PROPERTIES TIMEOUT 65)
    qt_add_executable(test-draft tests/test_draft.cpp wallet.cpp wallet.h)
    target_link_libraries(test-draft PRIVATE Qt6::Quick Qt6::Multimedia Qt6::Test)
    add_test(NAME draft COMMAND test-draft)
    qt_add_executable(test-dev-wallet tests/test_devwallet.cpp devwallet.cpp devwallet.h)
    target_include_directories(test-dev-wallet PRIVATE "${SODIUM_INCLUDE_DIR}")
    target_compile_definitions(test-dev-wallet PRIVATE SODIUM_STATIC)
    target_link_libraries(test-dev-wallet PRIVATE Qt6::Gui Qt6::Network Qt6::Test "${SODIUM_LIBRARY}")
    qt_add_resources(test-dev-wallet devnet_fixture PREFIX "/qt/qml/CathWallet"
        FILES assets/payment-demo.json)
    add_test(NAME dev-wallet COMMAND test-dev-wallet)
    foreach(width 320 390 1180)
        add_test(NAME layout-${width} COMMAND cath-wallet --layout-test ${width})
        set_tests_properties(layout-${width} PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
            TIMEOUT 12)
    endforeach()
endif()

if(BUILD_TESTING AND NOT ANDROID)
    qt_add_executable(test-books tests/test_books.cpp walletbooks.cpp walletbooks.h nativewallet.cpp nativewallet.h nodebridge.cpp nodebridge.h)
    target_include_directories(test-books PRIVATE "${SODIUM_INCLUDE_DIR}")
    target_compile_definitions(test-books PRIVATE SODIUM_STATIC)
    target_link_libraries(test-books PRIVATE Qt6::Gui Qt6::Network Qt6::Test "${SODIUM_LIBRARY}")
    add_test(NAME wallet-books-and-portable-recovery COMMAND test-books)
    set_tests_properties(wallet-books-and-portable-recovery PROPERTIES TIMEOUT 420)
    qt_add_executable(test-native tests/test_native.cpp nativewallet.cpp nativewallet.h nodebridge.cpp nodebridge.h)
    target_include_directories(test-native PRIVATE "${SODIUM_INCLUDE_DIR}")
    target_compile_definitions(test-native PRIVATE SODIUM_STATIC)
    target_link_libraries(test-native PRIVATE Qt6::Gui Qt6::Network Qt6::Test "${SODIUM_LIBRARY}")
    add_test(NAME native-batch-payment COMMAND test-native batchPayment)
    add_test(NAME mainnet-transfer-history COMMAND test-native mainnetHistory)
    add_test(NAME native-genesis-address COMMAND test-native genesisAddressProof)
    set_tests_properties(native-genesis-address PROPERTIES TIMEOUT 160)
    add_test(NAME native-recovery COMMAND test-native recovery)
    set_tests_properties(native-recovery PROPERTIES TIMEOUT 200)
endif()
