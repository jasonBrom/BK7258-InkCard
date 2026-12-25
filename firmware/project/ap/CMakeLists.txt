set(bosch "$ENV{INK_BSEC_STAGE}")
set(codec "$ENV{INK_READER_STAGE}")
set(inflate_src "${codec}/adler32.c" "${codec}/crc32.c" "${codec}/inffast.c"
                "${codec}/inflate.c" "${codec}/inftrees.c" "${codec}/zutil.c")
armino_component_register(
    SRCS "home_push.c" "control.c" "control_store.c" "air_usb.c" "offline.c" "monitor.c" "air.c" "inference.c" "hp354.c" "${bosch}/bsec_selectivity.c" "badge_app.c" "badge_core.c" "terminal.c" "board_io.c" "input_power.c"
         "tag.c" "elevation.c" "sensors.c" "display.c" "storage.c" "vendor/bme69x.c"
         "media.c" "model_slot.c" "nose.c" "voice.c" "local_words.c" "net_protocol.c" "connectivity.c" "controller.c" "ui.c" "book.c" "book_storage.c"
         "reader/document.c" "reader/package.c" "reader/markup.c" "reader/kindle.c" "reader/cover.c"
         ${inflate_src} "${codec}/tjpgd.c"
    INCLUDE_DIRS "." "vendor" "${codec}" "${bosch}"
    PRIV_REQUIRES media_service bk_cli wanson_armino driver fatfs bk_bluetooth bk_wifi bk_netif easy_flash psa_mbedtls json lwip_intf_v2_1
)
set_source_files_properties(${inflate_src} PROPERTIES COMPILE_DEFINITIONS Z_SOLO)
add_prebuilt_library(ink_bsec "${bosch}/libalgobsec.a")
target_link_libraries(${COMPONENT_LIB} PRIVATE ink_bsec m)
