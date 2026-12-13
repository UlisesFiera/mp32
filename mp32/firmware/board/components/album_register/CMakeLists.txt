idf_component_register(
    SRCS
        "album_register.c"
        "gatt_server.c"
        "metadata.c"

    INCLUDE_DIRS
        "main"

    REQUIRES
        bt
)
