idf_component_register(
    SRCS
        "rpc.c"
        "rpc_system.c"
        "rpc_storage.c"
        "rpc_app.c"
        "rpc_gui.c"
        "rpc_property.c"
        "rpc_stats.c"
    INCLUDE_DIRS "."
    REQUIRES furi furi_hal toolbox storage nanopb flipper_protobuf notification btshim datetime gui loader input assets fw_ota esp_wifi esp_netif esp_timer driver esp_hw_support
)
