idf_component_register(
    SRCS
        "main/album_register.c"
        "main/gatt_server.c"
        "main/metadata.c"

    INCLUDE_DIRS
        "main"

    REQUIRES
        bt
)
